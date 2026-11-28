/* Slim Basic. Author: Tóth Dániel <tothd@ujs.sk>. */
'use strict';
const $ = selector => document.querySelector(selector);
const editor = $('#editor');
const encoder = new TextEncoder();
const token = location.hash.slice(1) || sessionStorage.getItem('slim-session');
if (location.hash) {
  sessionStorage.setItem('slim-session', token);
  history.replaceState(null, '', location.pathname);
}
const state = {
  docsLabels: {}, catalog: [], path: '', saved: '', original: '', display: '', lineEnding: '\n',
  revision: 0, saveRevision: 0, connected: false, busy: false, running: false,
  action: false, closed: false, composing: false, undo: [], redo: [], historyBytes: 0,
  lastEdit: 0, completion: [], selected: 0, guide: null, frame: null,
  fontSize: Number(localStorage.getItem('slim-font-size')) || 16
};

async function api(name, body) {
  const response = await fetch(`/api/${name}`, {
    method: body === undefined ? 'GET' : 'POST', cache: 'no-store',
    headers: { 'X-Slim-Token': token || '', ...(body === undefined ? {} : { 'Content-Type': 'text/plain; charset=utf-8' }) }, body
  });
  if (!response.ok) throw new Error(await response.text());
  return response.headers.get('Content-Type')?.includes('application/json') ? response.json() : response.text();
}
let noticeTimer;
function notify(message) {
  $('#notice').textContent = message; $('#notice').hidden = false;
  clearTimeout(noticeTimer); noticeTimer = setTimeout(() => { $('#notice').hidden = true; }, 4000);
}
function sourceText() {
  if (editor.value === state.display) return state.original;
  return state.lineEnding === '\r\n' ? editor.value.replaceAll('\n', '\r\n') : editor.value;
}
function dirty() { return sourceText() !== state.saved; }
function updateLabel() {
  const name = state.path.split(/[\\/]/).pop() || 'Untitled.sb';
  $('#filename').textContent = name; $('#filename').title = state.path;
  $('#modified').hidden = !dirty();
  document.title = `${dirty() ? '● ' : ''}${name} · Slim Basic`;
}
function snapshot() {
  return { text: editor.value, start: editor.selectionStart, end: editor.selectionEnd, direction: editor.selectionDirection };
}
function remember(force = false) {
  const now = performance.now();
  if (force || now - state.lastEdit > 600 || !state.undo.length) {
    const item = snapshot(); state.undo.push(item); state.historyBytes += item.text.length * 2;
    while (state.undo.length > 128 || (state.historyBytes > 64 * 1024 * 1024 && state.undo.length > 1))
      state.historyBytes -= state.undo.shift().text.length * 2;
  }
  state.lastEdit = now; state.redo.length = 0;
}
function restoreHistory(redo = false) {
  if (state.busy) return;
  const from = redo ? state.redo : state.undo, to = redo ? state.undo : state.redo;
  if (!from.length) return;
  const item = from.pop(), current = snapshot();
  if (!redo) state.historyBytes -= item.text.length * 2;
  else state.historyBytes += current.text.length * 2;
  to.push(current); editor.value = item.text;
  editor.setSelectionRange(item.start, item.end, item.direction);
  state.lastEdit = 0; closeCompletions(); refresh();
}
function edit(start, end, text) {
  if (state.busy) return;
  const value = editor.value.slice(0, start) + text + editor.value.slice(end);
  if (value.length > 4 * 1024 * 1024 && encoder.encode(value).length > 16 * 1024 * 1024) {
    notify('Source limit: 16 MiB.'); return;
  }
  remember(true); editor.setRangeText(text, start, end, 'end'); editor.focus(); refresh();
}
function escapeHtml(value) { return value.replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;'); }
function highlight(source) {
  const pattern = /'[^\n]*|"(?:[^"\n]|"")*"|[\p{L}\p{M}_][\p{L}\p{M}\p{N}_.]*|\b\d+(?:\.\d+)?\b/gu;
  const kinds = new Map(state.catalog.map(item => [item.name.toLowerCase(), item.kind === 0 ? 'key' : 'api']));
  let result = '', at = 0;
  for (const match of source.matchAll(pattern)) {
    const word = match[0];
    const kind = word.startsWith("'") ? 'comment' : word.startsWith('"') ? 'string' : /^\d/.test(word) ? 'number' : kinds.get(word.toLowerCase());
    result += escapeHtml(source.slice(at, match.index));
    result += kind ? `<span class="tok-${kind}">${escapeHtml(word)}</span>` : escapeHtml(word);
    at = match.index + word.length;
  }
  return result + escapeHtml(source.slice(at)) + '\n';
}
function refresh() {
  if (state.frame) cancelAnimationFrame(state.frame);
  state.frame = requestAnimationFrame(() => {
    const text = editor.value;
    $('#highlight code').innerHTML = text.length < 300000 ? highlight(text) : escapeHtml(text) + '\n';
    $('#line-numbers').textContent = Array.from({ length: text.split('\n').length }, (_, i) => i + 1).join('\n');
    syncScroll(); updateCursor(); updateLabel(); state.frame = null;
  });
}
function syncScroll() {
  $('#highlight').style.transform = `translate(${-editor.scrollLeft}px, ${-editor.scrollTop}px)`;
  $('#line-numbers').scrollTop = editor.scrollTop;
  if (state.completion.length) positionCompletions(false);
}
function currentWord() {
  const at = editor.selectionStart;
  const prefix = editor.value.slice(0, at).match(/[\p{L}\p{M}\p{N}_.]+$/u)?.[0] || '';
  const suffix = editor.value.slice(at).match(/^[\p{L}\p{M}\p{N}_.]+/u)?.[0] || '';
  return { prefix, word: prefix + suffix, start: at - prefix.length };
}
function updateCursor() {
  const before = editor.value.slice(0, editor.selectionStart);
  $('#cursor-position').textContent = `Ln ${before.split('\n').length}, Col ${[...before.slice(before.lastIndexOf('\n') + 1)].length + 1}`;
  if (!state.completion.length) updateContext();
}
function closeCompletions() {
  state.completion = []; $('#completions').hidden = true; editor.removeAttribute('aria-activedescendant');
}

/* A font-matched mirror measures the actual caret, including tabs, Unicode,
 * horizontal scrolling and zoom. The popup has no fixed editor-side anchor. */
function positionCompletions(makeRoom = true) {
  if (!state.completion.length) return;
  const mirror = $('#caret-mirror'), style = getComputedStyle(editor);
  for (const property of ['font', 'letterSpacing', 'tabSize', 'paddingTop', 'paddingLeft', 'paddingRight', 'lineHeight'])
    mirror.style[property] = style[property];
  const marker = document.createElement('span'); marker.textContent = '\u200b';
  mirror.replaceChildren(document.createTextNode(editor.value.slice(0, editor.selectionStart)), marker,
    document.createTextNode(editor.value.slice(editor.selectionStart)));
  const area = editor.getBoundingClientRect(), origin = mirror.getBoundingClientRect(), caret = marker.getBoundingClientRect();
  const x = area.left + caret.left - origin.left - editor.scrollLeft;
  const y = area.top + caret.bottom - origin.top - editor.scrollTop + 4;
  if (makeRoom && y > area.bottom - 180 && editor.scrollHeight > editor.clientHeight) {
    const previous = editor.scrollTop;
    editor.scrollTop += y - (area.bottom - 180);
    if (editor.scrollTop !== previous) { syncScroll(); return; }
  }
  const popup = $('#completions');
  if (y < area.top || y > area.bottom + 8 || x < area.left-1 || x > area.right+1) { popup.hidden = true; return; }
  popup.hidden = false;
  popup.style.width = `${Math.max(120, Math.min(350, area.width - 16))}px`;
  popup.style.left = `${Math.max(area.left, Math.min(x, area.right - popup.offsetWidth))}px`;
  popup.style.top = `${y}px`;
  $('#completion-options').style.maxHeight = `${Math.max(45, Math.min(215, Math.min(innerHeight, area.bottom) - y - 12))}px`;
}
function complete(force = false) {
  if (state.composing) return;
  const word = currentWord(), line = editor.value.slice(0, editor.selectionStart).split('\n').at(-1);
  let quoted = false, comment = false;
  for (const character of line) {
    if (character === '"') quoted = !quoted;
    if (character === "'" && !quoted) { comment = true; break; }
  }
  if (quoted || comment || (!force && word.prefix.length < 2)) { closeCompletions(); return; }
  const prefix=word.prefix.toLowerCase();
  state.completion = allCommands().filter(item => (item.name.toLowerCase().startsWith(prefix) || (!prefix.includes('.') && item.name.split('.').at(-1).toLowerCase().startsWith(prefix))) && item.name.length > word.prefix.length);
  state.selected = 0; renderCompletions();
}
function renderCompletions() {
  const options = $('#completion-options'); options.replaceChildren();
  $('#completions').hidden = !state.completion.length;
  state.completion.forEach((item, index) => {
    const button = document.createElement('button');
    button.type = 'button'; button.className = 'completion-option'; button.role = 'option';
    button.id = `completion-${index}`; button.textContent = item.name;
    button.setAttribute('aria-selected', String(index === state.selected));
    button.addEventListener('pointerenter', () => { state.selected=index; for (const [i,option] of [...options.children].entries()) option.setAttribute('aria-selected',String(i===index)); editor.setAttribute('aria-activedescendant',`completion-${index}`); showGuide(item); });
    button.addEventListener('focus', () => showGuide(item));
    button.addEventListener('pointerdown', event => { event.preventDefault(); acceptCompletion(index); });
    options.append(button);
  });
  const selected = state.completion[state.selected];
  if (selected) {
    showGuide(selected);
    editor.setAttribute('aria-activedescendant', `completion-${state.selected}`);
    $(`#completion-${state.selected}`).scrollIntoView({ block: 'nearest' });
    positionCompletions();
  }
}
function acceptCompletion(index = state.selected) {
  const item = state.completion[index]; if (!item) return;
  const word = currentWord(); edit(word.start, word.start + word.word.length, item.name);
  closeCompletions(); showGuide(item);
}
function setGuideOpen(open) {
  $('#guide-panel').hidden = !open;
  $('#guide-toggle').setAttribute('aria-expanded', String(open));
  positionCompletions();
}
function showGuide(item, parameter = -1) {
  if (!item) return;
  state.guide = item;
  const labels=state.docsLabels;
  const doc = item.doc || {}, example = doc.example || {};
  $('#guide-title').textContent = item.name;
  $('#guide-kind').textContent = item.kind === 1 ? labels.method || 'Method' : item.kind === 2 ? (item.args === 2 ? labels.event || 'Event' : item.args ? labels.property_read_write || 'Property' : labels.property_read_only || 'Property') : item.kind === 3 ? labels.subroutine || 'Subroutine' : labels.language || 'Language';
  $('#guide-signature').textContent = doc.signature || item.name + (item.kind === 1 || item.kind === 3 ? '(' + (doc.parameters || Array.from({length:item.args}, (_,i) => ({name:'argument' + (i+1)}))).map(p => p.name).join(', ') + ')' : '');
  $('#guide-help').textContent = doc.description || item.help || '';
  $('#guide-status').textContent = doc.support || '';
  $('#guide-example').textContent = example.code ?? item.example ?? '';
  $('#guide-explanation').textContent = example.explanation || '';
  const params = $('#guide-parameters'); params.replaceChildren();
  if (doc.parameters?.length) {
    const heading = document.createElement('h4'); heading.textContent = labels.parameters || 'Parameters';
    const list = document.createElement('dl'); params.append(heading, list);
    doc.parameters.forEach((p, i) => {
      const term = document.createElement('dt'), desc = document.createElement('dd');
      term.textContent = p.name; term.classList.toggle('active', i === parameter);
      desc.textContent = p.description || ''; list.append(term, desc);
    });
  }
  const returns = $('#guide-returns'); returns.replaceChildren();
  if (doc.returns) { const h = document.createElement('h4'), p = document.createElement('p'); h.textContent = labels.returns || 'Returns'; p.textContent = doc.returns; returns.append(h,p); }
}
function userSubs() {
  return [...editor.value.matchAll(/^\s*Sub\s+([\p{L}_][\p{L}\p{N}_]*)/gimu)].map(m => ({name:m[1], kind:3, args:0, help:'Subroutine defined in this program. Variables are shared globally.', example:m[1]+'()'}));
}
function allCommands() { return [...state.catalog, ...userSubs()]; }
function updateContext() {
  const before = editor.value.slice(0, editor.selectionStart);
  // Scan code, ignoring strings and comments; keep the innermost unfinished call.
  const stack = []; let quoted=false, comment=false, code='';
  for (let i=0; i<before.length; i++) {
    const c=before[i];
    if (c==='\n') { comment=false; code+=' '; continue; }
    if (comment) continue;
    if (c==='"') { if (quoted && before[i+1]==='"') { i++; continue; } quoted=!quoted; code+=' '; continue; }
    if (quoted) continue;
    if (c==="'") { comment=true; continue; }
    if (c==='(') { stack.push({name:code.match(/[\p{L}\p{N}_.]+$/u)?.[0], parameter:0}); code+=' '; }
    else if (c===')') { stack.pop(); code+=' '; }
    else if (c==='[') { stack.push({array:true}); code+=' '; }
    else if (c===']') { if(stack.at(-1)?.array) stack.pop(); code+=' '; }
    else if (c===',') { if(stack.length) stack.at(-1).parameter++; code+=' '; }
    else code+=c;
  }
  if (comment) return;
  const commands=allCommands(), word=currentWord().word.toLowerCase();
  const exact=commands.find(x => x.name.toLowerCase()===word);
  const call=[...stack].reverse().find(c => c.name && commands.some(x=>x.name.toLowerCase()===c.name.toLowerCase()));
  if (exact && !quoted) showGuide(exact);
  else if (call) showGuide(commands.find(x=>x.name.toLowerCase()===call.name.toLowerCase()),call.parameter);
}
async function loadDocs(language) {
  const docs=await api('docs?lang='+encodeURIComponent(language));
  const english=language==='en'?docs:await api('docs?lang=en');
  const entries=data=>['methods','properties','events','keywords'].flatMap(k=>{
    if(data[k] !== undefined && !Array.isArray(data[k])) throw new Error('Invalid documentation: '+k+' must be an array.');
    return data[k] || [];
  });
  state.docsLabels={...english.ui,...docs.ui};
  const labels=state.docsLabels;
  for(const [id,key] of [['guide-heading','title'],['guide-hint','hint'],['guide-example-heading','example'],['guide-insert-example','insert_example']]) if(labels[key]) $('#'+id).textContent=labels[key];
  if(labels.documentation_language) $('#docs-language').setAttribute('aria-label',labels.documentation_language);
  const byId=new Map(entries(english).filter(x=>typeof x.id==='string').map(x=>[x.id.toLowerCase(),x]));
  for(const doc of entries(docs)) if(typeof doc.id==='string') {const key=doc.id.toLowerCase(),base=byId.get(key)||{};byId.set(key,{...base,...doc,example:{...base.example,...doc.example}});}
  for (const item of state.catalog) item.doc=byId.get(item.name.toLowerCase());
  showGuide(state.guide || state.catalog[0]);
}
async function loadDocument(replace = true) {
  const doc = await api('document'); state.saved = doc.saved; state.path = doc.path;
  if (replace) {
    state.original = doc.text; state.display = doc.text.replaceAll('\r\n', '\n').replaceAll('\r', '\n');
    state.lineEnding = doc.text.includes('\r\n') && !doc.text.replaceAll('\r\n', '').includes('\n') ? '\r\n' : '\n';
    editor.value = state.display; editor.setSelectionRange(0, 0); editor.scrollTop = editor.scrollLeft = 0;
    state.undo.length = state.redo.length = state.historyBytes = 0; closeCompletions(); refresh();
  }
  updateLabel();
}
function updateButtons() {
  for (const button of document.querySelectorAll('[data-action]')) {
    const name = button.dataset.action;
    if (name === 'run') button.disabled = !state.connected || state.busy || state.running;
    else if (name === 'stop') button.disabled = !state.running;
    else if (['new', 'open', 'save', 'save-as', 'check', 'export'].includes(name)) button.disabled = !state.connected || state.busy;
  }
  editor.readOnly = !state.connected || state.busy;
}
async function applyState(next) {
  state.connected = true; state.running = next.running; state.busy = next.busy; state.path = next.path;
  $('#status-message').textContent = next.message;
  if (next.diagnostic) showDiagnostic(next.diagnostic);
  if (state.revision !== next.documentRevision) {
    await loadDocument(); state.revision = next.documentRevision; state.saveRevision = next.saveRevision;
  } else if (state.saveRevision !== next.saveRevision) {
    await loadDocument(false); state.saveRevision = next.saveRevision;
  }
  updateButtons(); updateLabel();
}
async function saveDocument(as = false) {
  await applyState(await api(as ? 'save-as' : 'save', sourceText()));
  while (state.busy && !state.closed) {
    await new Promise(resolve => setTimeout(resolve, 120)); await applyState(await api('state'));
  }
  return !dirty();
}
async function mayReplace() {
  if (!dirty()) return true;
  const dialog = $('#confirm-dialog');
  const result = await new Promise(resolve => {
    dialog.addEventListener('close', () => resolve(dialog.returnValue), { once: true });
    dialog.returnValue = 'cancel'; dialog.showModal();
  });
  return result === 'discard' || (result === 'save' && await saveDocument());
}
function showDiagnostic(message, success = false) {
  $('#diagnostic').hidden = false; $('#diagnostic').classList.toggle('success', success);
  $('#diagnostic-text').textContent = message;
  const match = message.match(/^(\d+):(\d+):/);
  if (!success && match) {
    const line = Number(match[1]), column = Number(match[2]), lines = editor.value.split('\n');
    let at = lines.slice(0, line - 1).reduce((sum, text) => sum + text.length + 1, 0);
    at += new TextDecoder().decode(encoder.encode(lines[line - 1] || '').slice(0, column - 1)).length;
    editor.focus(); editor.setSelectionRange(at, at);
    editor.scrollTop = Math.max(0, (line - 1) * state.fontSize * 1.75 - editor.clientHeight / 2); syncScroll(); updateCursor();
  }
}
function find(backwards = false) {
  const needle = $('#find-text').value; if (!needle) return;
  const matches = [...editor.value.matchAll(new RegExp(needle.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), 'giu'))];
  const at = backwards ? editor.selectionStart : editor.selectionEnd;
  const match = backwards ? matches.findLast(item => item.index < at) || matches.at(-1) : matches.find(item => item.index >= at) || matches[0];
  if (!match) { notify('No match.'); return; }
  editor.setSelectionRange(match.index, match.index + match[0].length);
  editor.scrollTop = Math.max(0, (editor.value.slice(0, match.index).split('\n').length - 1) * state.fontSize * 1.75 - editor.clientHeight / 2);
  syncScroll(); updateCursor();
}
function replace(all = false) {
  const needle = $('#find-text').value, replacement = $('#replace-text').value; if (!needle) return;
  if (all) {
    let count = 0;
    const next = editor.value.replace(new RegExp(needle.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), 'giu'), () => { count++; return replacement; });
    if (count) edit(0, editor.value.length, next); notify(`Replaced ${count} occurrences.`);
  } else {
    const selected = editor.value.slice(editor.selectionStart, editor.selectionEnd);
    if (selected.localeCompare(needle, undefined, { sensitivity: 'accent' }) === 0) edit(editor.selectionStart, editor.selectionEnd, replacement);
    find();
  }
}
function zoom(delta, reset = false) {
  state.fontSize = reset ? 16 : Math.max(12, Math.min(36, state.fontSize + delta));
  document.documentElement.style.setProperty('--font-size', `${state.fontSize}px`);
  $('#zoom-level').textContent = `${state.fontSize} px`; localStorage.setItem('slim-font-size', state.fontSize); syncScroll();
}
async function action(name) {
  if (name === 'find') { closeCompletions(); $('#find-panel').hidden = false; $('#find-text').focus(); $('#find-text').select(); return; }
  if (name === 'close-find') { $('#find-panel').hidden = true; editor.focus(); return; }
  if (name === 'close-diagnostic') { $('#diagnostic').hidden = true; return; }
  if (name === 'find-previous') { find(true); return; }
  if (name === 'replace' || name === 'replace-all') { replace(name === 'replace-all'); return; }
  if (name === 'theme') { document.body.classList.toggle('dark'); localStorage.setItem('slim-theme', document.body.classList.contains('dark') ? 'dark' : 'light'); return; }
  if (name === 'guide') { setGuideOpen($('#guide-panel').hidden); return; }
  if (name === 'close-guide') { setGuideOpen(false); editor.focus(); return; }
  if (name === 'insert-example') {
    if (state.guide) { edit(editor.selectionStart, editor.selectionEnd, (state.guide.doc?.example?.code ?? state.guide.example) + '\n'); editor.focus(); } return;
  }
  if (name === 'stop') { await applyState(await api('stop', '')); return; }
  if (state.action || state.busy || !state.connected) return;
  state.action = true; closeCompletions();
  try {
    if (['new', 'open', 'shutdown'].includes(name) && !await mayReplace()) return;
    if (name === 'shutdown') {
      await api('shutdown', ''); state.closed = true; state.connected = false;
      $('#status-message').textContent = 'Slim Basic has closed. You may close this tab.'; updateButtons(); return;
    }
    if (name === 'save' || name === 'save-as') { await saveDocument(name === 'save-as'); return; }
    if (name === 'check') {
      const result = await api('check', sourceText()); showDiagnostic(result.ok ? 'Syntax and API validation passed.' : result.error, result.ok); return;
    }
    if (name === 'run' && state.running) return;
    if (['run', 'new', 'open', 'export'].includes(name)) {
      $('#diagnostic').hidden = true; await applyState(await api(name, sourceText()));
      if (name !== 'run') editor.focus();
    }
  } catch (error) { showDiagnostic(error.message); }
  finally { state.action = false; }
}
function dispatch(name) { action(name).catch(error => showDiagnostic(error.message)); }
document.addEventListener('click', event => {
  const button = event.target.closest('[data-action]');
  if (button) { event.preventDefault(); dispatch(button.dataset.action); }
});
editor.addEventListener('beforeinput', event => {
  if (event.inputType === 'historyUndo' || event.inputType === 'historyRedo') {
    event.preventDefault(); restoreHistory(event.inputType === 'historyRedo'); return;
  }
  if (!state.composing) remember(event.inputType.includes('Paste') || event.inputType.includes('LineBreak'));
});
editor.addEventListener('input', () => {
  if (editor.value.length > 4 * 1024 * 1024 && encoder.encode(editor.value).length > 16 * 1024 * 1024) { restoreHistory(); notify('Source limit: 16 MiB.'); }
  refresh(); if (!state.composing) complete();
});
editor.addEventListener('compositionstart', () => { remember(true); state.composing = true; editor.classList.add('composing'); closeCompletions(); });
editor.addEventListener('compositionend', () => { state.composing = false; editor.classList.remove('composing'); refresh(); });
editor.addEventListener('scroll', syncScroll);
editor.addEventListener('click', () => { closeCompletions(); state.lastEdit = 0; updateCursor(); });
editor.addEventListener('select', updateCursor);
editor.addEventListener('keyup', () => { updateCursor(); if (state.completion.length) positionCompletions(); });
editor.addEventListener('keydown', event => {
  if (event.isComposing || state.composing || event.keyCode === 229) return;
  if (state.completion.length && ['ArrowUp', 'ArrowDown', 'Enter', 'Tab', 'Escape'].includes(event.key)) {
    event.preventDefault();
    if (event.key === 'Escape') closeCompletions();
    else if (event.key === 'Enter' || event.key === 'Tab') acceptCompletion();
    else { state.selected = (state.selected + (event.key === 'ArrowUp' ? -1 : 1) + state.completion.length) % state.completion.length; renderCompletions(); }
    return;
  }
  if (['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown', 'Home', 'End', 'PageUp', 'PageDown'].includes(event.key)) { state.lastEdit = 0; closeCompletions(); }
  if (event.key === 'Tab') { event.preventDefault(); edit(editor.selectionStart, editor.selectionEnd, '  '); }
  else if (event.key === 'Enter') {
    event.preventDefault(); const before = editor.value.slice(0, editor.selectionStart).split('\n').at(-1);
    edit(editor.selectionStart, editor.selectionEnd, '\n' + before.match(/^ */)[0].slice(0, 200)); closeCompletions();
  } else if (event.key === 'Escape') { closeCompletions(); $('#find-panel').hidden = true; }
});
document.addEventListener('keydown', event => {
  if (event.defaultPrevented || event.isComposing || state.composing || event.keyCode === 229 || state.closed) return;
  if (event.key === 'F1') { event.preventDefault(); setGuideOpen(true); if(state.completion.length)showGuide(state.completion[state.selected]);else updateContext(); return; }
  if (event.key === 'F5' || event.key === 'F6') { event.preventDefault(); dispatch(event.key === 'F5' ? 'run' : 'stop'); return; }
  if (!event.ctrlKey && !event.metaKey) return;
  const key = event.key.toLowerCase(), shortcuts = { n: 'new', o: 'open', s: event.shiftKey ? 'save-as' : 'save', e: 'export', f: 'find' };
  if (shortcuts[key]) { event.preventDefault(); dispatch(shortcuts[key]); }
  else if (key === ' ' && document.activeElement === editor) { event.preventDefault(); complete(true); }
  else if ((key === 'z' || key === 'y') && document.activeElement === editor) { event.preventDefault(); restoreHistory(key === 'y' || event.shiftKey); }
  else if (['+', '=', '-', '0'].includes(key)) { event.preventDefault(); zoom(key === '-' ? -2 : 2, key === '0'); }
});
$('#find-panel').addEventListener('submit', event => { event.preventDefault(); find(); });
for (const id of ['#find-text', '#replace-text']) $(id).addEventListener('keydown', event => {
  if (event.isComposing) return;
  if (event.key === 'Escape') dispatch('close-find');
  if (event.key === 'Enter') { event.preventDefault(); id === '#find-text' ? find(event.shiftKey) : replace(event.ctrlKey || event.metaKey); }
});
$('#docs-language').addEventListener('change', async event => { try { await loadDocs(event.target.value); localStorage.setItem('slim-docs-language',event.target.value); } catch(error) { showDiagnostic(error.message); } });
window.addEventListener('resize', () => positionCompletions());
window.addEventListener('beforeunload', event => { if (dirty() && !state.closed) { event.preventDefault(); event.returnValue = ''; } });
document.addEventListener('wheel', event => { if (event.ctrlKey || event.metaKey) { event.preventDefault(); zoom(event.deltaY < 0 ? 2 : -2); } }, { passive: false });
async function poll() {
  if (state.closed) return;
  try { if (!state.action) await applyState(await api('state')); }
  catch (error) { state.connected = false; updateButtons(); $('#status-message').textContent = `Connection lost. ${error.message}`; }
  finally { if (!state.closed) setTimeout(poll, state.running ? 100 : 400); }
}
async function initialize() {
  document.body.classList.toggle('dark', localStorage.getItem('slim-theme') === 'dark'); zoom(0); updateButtons();
  if (!token || !/^[a-f0-9]{64}$/.test(token)) { $('#status-message').textContent = 'Open the complete session URL printed by Slim Basic.'; return; }
  try {
    state.catalog = (await api('catalog')).sort((a,b)=>a.name.localeCompare(b.name)); state.guide = state.catalog.find(item => item.name === 'TextWindow.WriteLine');
    const languages = await api('languages');
    const select = $('#docs-language'); select.replaceChildren();
    for (const language of languages) { const option = document.createElement('option'); option.value=language; option.textContent=language; select.append(option); }
    if (!languages.length) { const option=document.createElement('option'); option.value='en'; option.textContent='en'; select.append(option); }
    select.value=languages.includes(localStorage.getItem('slim-docs-language')) ? localStorage.getItem('slim-docs-language') : 'en';
    try { await loadDocs(select.value || 'en'); } catch(error) { notify(error.message); showGuide(state.guide); }
    await applyState(await api('state')); editor.focus(); refresh(); poll();
  } catch (error) { showDiagnostic(error.message); }
}
initialize();
