/* UTF-8 editor and SDL2 presentation. The embedded bitmap font covers Latin-1
 * and Hungarian double-acute letters. Cursor offsets are UTF-8 byte offsets. */
static unsigned utf8(const char *text, size_t *used) {
    const char *next = text;
    unsigned value = slim_decode_utf8(&next);
    *used = next == text ? 1 : (size_t)(next - text);
    return value;
}

static size_t previous(const char * s, size_t at) {
    if (!at) return 0;
    at--;
    while (at && ((unsigned char) s[at] & 0xc0) == 0x80) at--;
    return at;
}

static size_t following(const char * s, size_t at) {
    if (!s[at]) return at;
    size_t n;
    utf8(s + at, & n);
    return at + n;
}

static int glyph_index(unsigned c) {
    return font_index(c);
}

static SW * iw;
static SR * ir;
static int editor_font_size = 16;
static int text_width(void) {
    return (editor_font_size + 1) / 2;
}

static int text_height(void) {
    return editor_font_size + 2;
}

static void ink(U32 c) {
    sd.SetRenderDrawColor(ir,(c >> 16) & 255,(c >> 8) & 255, c & 255, 255);
}

static void box(int x, int y, int w, int h, U32 c) {
    ink(c);
    Rect r = { x, y, w, h };
    sd.RenderFillRect(ir, & r);
}

static void outline(int x, int y, int w, int h, U32 c) {
    ink(c);
    Rect r = { x, y, w, h };
    sd.RenderDrawRect(ir, & r);
}

static void glyph(int x, int y, unsigned c, U32 colorv) {
    ink(colorv);
    const unsigned char * g = glyphs[glyph_index(c)];
    for (int yy = 0; yy < 16; yy++) for (int xx = 0; xx < 8; xx++) if (g[yy] & (1 << (7 - xx))) sd.RenderDrawPoint(ir, x + xx, y + yy);
}

static void textglyph(int x, int y, unsigned c, U32 colorv) {
    ink(colorv);
    const unsigned char * g = glyphs[glyph_index(c)];
    int w = text_width();
    for (int yy = 0; yy < editor_font_size; yy++) for (int xx = 0; xx < w; xx++) if (g[yy * 16 / editor_font_size] & (128 >> (xx * 8 / w))) sd.RenderDrawPoint(ir, x + xx, y + yy);
}

static void drawtext(int x, int y, const char * s, U32 c) {
    int start = x;
    while (* s) {
        size_t n;
        unsigned cp = utf8(s, & n);
        s += n;
        if (cp == '\n') {
            y += 18;
            x = start;
            continue;
        }
        glyph(x, y, cp, c);
        x += 8;
    }
}

static void wraptext(int x, int y, int width, const char * s, U32 c) {
    int col = 0, max = width / 8;
    if (max < 1) return;
    while (* s) {
        if (* s != ' ' && * s != '\n' && * s != '\t') {
            const char * end = s;
            int word = 0;
            while (* end && * end != ' ' && * end != '\n' && * end != '\t') {
                size_t n;
                utf8(end, & n);
                end += n;
                word++;
            }
            if (col && word <= max && col + word > max) {
                y += 18;
                col = 0;
            }
            while (s < end) {
                size_t n;
                unsigned cp = utf8(s, & n);
                s += n;
                if (col >= max) {
                    y += 18;
                    col = 0;
                }
                glyph(x + 8 * col++, y, cp, c);
            }
            continue;
        }
        size_t n;
        unsigned cp = utf8(s, & n);
        s += n;
        if (cp == '\n') {
            y += 18;
            col = 0;
        } else if (col < max) {
            glyph(x + 8 * col++, y, cp == '\t' ? ' ' : cp, c);
        }
    }
}

#define EDIT_LIMIT (16u*1024u*1024u)
#define HISTORY_LIMIT 128
typedef struct {
    char * text;
    size_t cur, anchor;
} Snapshot;
typedef struct {
    char * text, * saved;
    size_t len, cur, anchor;
    char path[PATH_MAX];
    size_t * lines;
    int nlines, top, left, goal;
    Snapshot undo[HISTORY_LIMIT], redo[HISTORY_LIMIT];
    int nu, nr;
    size_t hist_bytes;
    char find[512], replacement[512], console_input[2048];
    int find_open, focus;
    int completion, cs, cn;
    const API * suggestions[256];
    size_t prefix;
    int dialog, dialog_after;
    char dialog_title[128];
    char console[131072], message[512];
    int console_scroll;
    size_t console_anchor, console_cursor;
    #ifdef _WIN32
    SlimProcess child_process;
    HANDLE child_out_handle, child_in_handle;
    int child;
#else
    pid_t child;
    int child_out, child_in;
#endif
    int stopping;
    U32 stop_time;
    char run_dir[PATH_MAX];
    int w, h, quit, drag, suppress_text;
    const API * help;
} IDE;
static IDE ed;
static unsigned slim_document_revision, slim_save_revision;
static int isdirty(void) {
    return strcmp(ed.text, ed.saved) != 0;
}

static void reindex(void) {
    free(ed.lines);
    ed.nlines = 1;
    for (size_t i = 0; i < ed.len; i++) if (ed.text[i] == '\n') ed.nlines++;
    ed.lines = mem((size_t)(ed.nlines + 1) * sizeof(size_t));
    int row = 1;
    for (size_t i = 0; i < ed.len; i++) if (ed.text[i] == '\n') ed.lines[row++] = i + 1;
    ed.lines[ed.nlines] = ed.len;
}

static int cursor_row(void) {
    int l = 0, r = ed.nlines;
    while (l + 1 < r) {
        int m = (l + r) / 2;
        if (ed.lines[m] <= ed.cur) l = m;
        else r = m;
    }
    return l;
}

static int column_at(size_t start, size_t end) {
    int n = 0;
    for (size_t p = start; p < end && ed.text[p] && ed.text[p] != '\n'; p = following(ed.text, p)) n += ed.text[p] == '\t' ? 2 : 1;
    return n;
}

static int cursor_col(void) {
    return column_at(ed.lines[cursor_row()], ed.cur);
}

static int editor_width(void) {
    return ed.w - 324;
}

static int editor_y(void) {
    return ed.find_open ? 123 : 75;
}

static int console_y(void) {
    return ed.h - 210;
}

static int visible_rows(void) {
    int n = (console_y() - editor_y() - 6) / text_height();
    return n > 1 ? n : 1;
}

static void ensure_visible(void) {
    int row = cursor_row(), col = cursor_col(), rows = visible_rows(), cols = (editor_width() - 68) / text_width();
    if (row < ed.top) ed.top = row;
    if (row >= ed.top + rows) ed.top = row - rows + 1;
    if (col < ed.left) ed.left = col;
    if (col >= ed.left + cols) ed.left = col - cols + 1;
    if (ed.top < 0) ed.top = 0;
    if (ed.left < 0) ed.left = 0;
}

static void setmessage(const char * fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ed.message, sizeof(ed.message), fmt, ap);
    va_end(ap);
}

static void free_snapshots(Snapshot * h, int * n) {
    for (int i = 0; i < * n; i++) {
        ed.hist_bytes -= strlen(h[i].text) + 1;
        free(h[i].text);
    }
    * n = 0;
}

static void push_snapshot(Snapshot * h, int * n) {
    if (* n == HISTORY_LIMIT) {
        ed.hist_bytes -= strlen(h[0].text) + 1;
        free(h[0].text);
        memmove(h, h + 1,(HISTORY_LIMIT - 1) * sizeof(* h));
        (* n)--;
    }
    h[* n] = (Snapshot) { dupstr(ed.text), ed.cur, ed.anchor };
    ed.hist_bytes += ed.len + 1;
    (* n)++;
}

static void save_undo(void) {
    free_snapshots(ed.redo, & ed.nr);
    while (ed.nu && ed.hist_bytes + ed.len + 1 > 64u * 1024u * 1024u) {
        ed.hist_bytes -= strlen(ed.undo[0].text) + 1;
        free(ed.undo[0].text);
        memmove(ed.undo, ed.undo + 1,(size_t)(-- ed.nu) * sizeof(Snapshot));
    }
    push_snapshot(ed.undo, & ed.nu);
}

static void restore_snapshot(int redo) {
    Snapshot * from = redo ? ed.redo : ed.undo, * to = redo ? ed.undo : ed.redo;
    int * nf = redo ? & ed.nr : & ed.nu, * nt = redo ? & ed.nu : & ed.nr;
    if (!* nf) return;
    push_snapshot(to, nt);
    Snapshot s = from[-- * nf];
    ed.hist_bytes -= strlen(s.text) + 1;
    free(ed.text);
    ed.text = s.text;
    ed.len = strlen(ed.text);
    ed.cur = s.cur;
    ed.anchor = s.anchor;
    reindex();
    ensure_visible();
    ed.completion = 0;
}

static void replace_range(size_t a, size_t b, const char * s, int history) {
    if (a > b) {
        size_t t = a;
        a = b;
        b = t;
    }
    size_t n = strlen(s);
    if (ed.len - (b - a) + n > EDIT_LIMIT) {
        setmessage("File limit: 16 MiB.");
        return;
    }
    if (history) save_undo();
    size_t len = ed.len - (b - a) + n;
    char * p = mem(len + 1);
    memcpy(p, ed.text, a);
    memcpy(p + a, s, n);
    memcpy(p + a + n, ed.text + b, ed.len - b + 1);
    free(ed.text);
    ed.text = p;
    ed.len = len;
    ed.cur = ed.anchor = a + n;
    ed.goal = - 1;
    reindex();
    ensure_visible();
}

static void insert(const char * s) {
    replace_range(ed.cur, ed.anchor, s, 1);
}

static int wordbyte(unsigned char c) {
    return isalnum(c) || c == '_' || c == '.' || c >= 128;
}

static void context_help(void) {
    size_t a = ed.cur, b = a;
    while (a && wordbyte((unsigned char) ed.text[a - 1])) a--;
    while (wordbyte((unsigned char) ed.text[b])) b++;
    if (b - a > 255) return;
    char name[256];
    memcpy(name, ed.text + a, b - a);
    name[b - a] = 0;
    const API * api = lookup(methods, LEN(methods), name);
    if (!api) api = lookup(properties, LEN(properties), name);
    if (!api) api = lookup(keywords, LEN(keywords), name);
    if (api) ed.help = api;
}

static void add_suggestions(const API * a, size_t count, const char * prefix, size_t len) {
    for (size_t i = 0; i < count && ed.cn < 256; i++) if (!strncasecmp(a[i].name, prefix, len) && strlen(a[i].name) > len) ed.suggestions[ed.cn++] = a + i;
}

static void complete_update(int force) {
    ed.cn = ed.cs = 0;
    size_t start = ed.cur;
    while (start && wordbyte((unsigned char) ed.text[start - 1])) start--;
    ed.prefix = start;
    size_t n = ed.cur - start;
    if (!n && !force) {
        ed.completion = 0;
        context_help();
        return;
    }
    size_t ls = ed.lines[cursor_row()];
    int quoted = 0;
    for (size_t k = ls; k < ed.cur; k++) {
        if (ed.text[k] == '"') quoted = !quoted;
        if (ed.text[k] == '\'' && !quoted) {
            ed.completion = 0;
            return;
        }
    }
    if (quoted) {
        ed.completion = 0;
        return;
    }
    add_suggestions(keywords, LEN(keywords), ed.text + start, n);
    add_suggestions(methods, LEN(methods), ed.text + start, n);
    add_suggestions(properties, LEN(properties), ed.text + start, n);
    ed.completion = ed.cn > 0;
    if (ed.cn) ed.help = ed.suggestions[0];
    else context_help();
}

static void accept_completion(void) {
    if (!ed.completion || !ed.cn) return;
    const API * a = ed.suggestions[ed.cs];
    replace_range(ed.prefix, ed.cur, a->name, 1);
    ed.completion = 0;
    ed.help = a;
}

static int match_at(size_t p) {
    size_t n = strlen(ed.find);
    return n && p + n <= ed.len && !strncasecmp(ed.text + p, ed.find, n);
}

static void find_next(int backwards) {
    size_t n = strlen(ed.find);
    if (!n) return;
    size_t a = ed.cur < ed.anchor ? ed.cur : ed.anchor, b = ed.cur > ed.anchor ? ed.cur : ed.anchor;
    int selected = b - a == n && match_at(a);
    size_t start = backwards ? (selected ? a : ed.cur) :(selected ? b : ed.cur);
    for (size_t i = 0; i <= ed.len; i++) {
        size_t at = backwards ? (start + ed.len - i) % (ed.len + 1) :(start + i) % (ed.len + 1);
        if (match_at(at)) {
            ed.anchor = at;
            ed.cur = at + n;
            ensure_visible();
            setmessage("Match: line %d", cursor_row() + 1);
            return;
        }
    }
    setmessage("No match.");
}

static void replace_one(void) {
    size_t a = ed.cur < ed.anchor ? ed.cur : ed.anchor, b = ed.cur > ed.anchor ? ed.cur : ed.anchor;
    if (b - a == strlen(ed.find) && match_at(a)) replace_range(a, b, ed.replacement, 1);
    find_next(0);
}

static void replace_all(void) {
    size_t n = strlen(ed.find), r = strlen(ed.replacement);
    if (!n) return;
    size_t count = 0;
    for (size_t i = 0; i + n <= ed.len;) if (match_at(i)) {
        count++;
        i += n;
    } else i++;
    if (!count) {
        setmessage("No match.");
        return;
    }
    size_t len = ed.len - count * n + count * r;
    if (len > EDIT_LIMIT) {
        setmessage("Replacement exceeds file size limit.");
        return;
    }
    char * s = mem(len + 1);
    size_t j = 0;
    for (size_t i = 0; i < ed.len;) if (match_at(i)) {
        memcpy(s + j, ed.replacement, r);
        j += r;
        i += n;
    } else s[j++] = ed.text[i++];
    save_undo();
    free(ed.text);
    ed.text = s;
    ed.len = len;
    ed.cur = ed.anchor = 0;
    reindex();
    ensure_visible();
    setmessage("Replaced %zu occurrences.", count);
}

static size_t console_rows[131073];
static int console_row_count;
static void console_layout(void);
static int console_first_row(void);
static int console_visible_rows(void);
static void console_append(const char * s) {
    int preserve_view = ed.console_anchor != ed.console_cursor || ed.console_scroll > 0;
    size_t view_offset = 0;
    if (preserve_view) {
        console_layout();
        view_offset = console_rows[console_first_row()];
    }
    size_t old = strlen(ed.console), n = strlen(s), cap = sizeof(ed.console) - 1;
    if (n >= cap) {
        s += n - cap;
        n = cap;
        old = 0;
        ed.console_anchor = ed.console_cursor = 0;
        preserve_view = 0;
    }
    if (old + n > cap) {
        size_t cut = old + n - cap;
        while (cut < old && ed.console[cut] != '\n') cut++;
        if (cut < old) cut++;
        memmove(ed.console, ed.console + cut, old - cut);
        old -= cut;
        view_offset = view_offset > cut ? view_offset - cut : 0;
        ed.console_anchor = ed.console_anchor > cut ? ed.console_anchor - cut : 0;
        ed.console_cursor = ed.console_cursor > cut ? ed.console_cursor - cut : 0;
    }
    memcpy(ed.console + old, s, n + 1);
    if (!preserve_view) ed.console_scroll = 0;
    else {
        console_layout();
        int first = 0;
        while (first + 1 < console_row_count && console_rows[first + 1] <= view_offset) first++;
        ed.console_scroll = console_row_count - console_visible_rows() - first;
        console_first_row();
    }
}

static void new_document(const char * s, const char * path) {
    slim_document_revision++;
    free(ed.text);
    free(ed.saved);
    ed.text = dupstr(s);
    ed.saved = dupstr(s);
    ed.len = strlen(s);
    ed.cur = ed.anchor = 0;
    ed.top = ed.left = 0;
    ed.goal = - 1;
    snprintf(ed.path, sizeof(ed.path), "%s", path ? path : "");
    free_snapshots(ed.undo, & ed.nu);
    free_snapshots(ed.redo, & ed.nr);
    reindex();
    ed.completion = 0;
    ed.focus = 0;
}

static void path_dialog(int action);
static void start_export(const char * path);
static int file_busy(void);
static int save_document(const char * selected) {
    char stable[PATH_MAX];
    if (strlen(selected) >= sizeof(stable)) {
        setmessage("Path is too long.");
        return 0;
    }
    strcpy(stable, selected);
    const char * path = stable;
    char tmp[PATH_MAX];
    if (strlen(path) + 16 >= sizeof(tmp)) {
        setmessage("Path is too long.");
        return 0;
    }
    memcpy(tmp, path, strlen(path));
    memcpy(tmp + strlen(path), ".tmpXXXXXX", 11);
    int fd = slim_mkstemp(tmp);
    if (fd < 0) {
        setmessage("Save: %s", strerror(errno));
        return 0;
    }
    FILE * f = fdopen(fd, "wb");
    if (!f) {
        close(fd);
        slim_unlink(tmp);
        setmessage("Save: %s", strerror(errno));
        return 0;
    }
    int ok = fwrite(ed.text, 1, ed.len, f) == ed.len;
    if (fclose(f)) ok = 0;
    if (ok && slim_replace(tmp, path) == 0) {
        if (path != ed.path) snprintf(ed.path, sizeof(ed.path), "%s", path);
        free(ed.saved);
        ed.saved = dupstr(ed.text);
        slim_save_revision++;
        setmessage("Saved: %s", path);
        return 1;
    }
    slim_unlink(tmp);
    setmessage("Save failed: %s", strerror(errno));
    return 0;
}

static void perform_action(int action);
static void request_action(int action) {
    if (file_busy()) return;
    if ((action == 1 || action == 2 || action == 9) && isdirty()) {
        ed.dialog = 3;
        ed.dialog_after = action;
        ed.completion = 0;
        snprintf(ed.dialog_title, sizeof(ed.dialog_title), "Changes have not been saved.");
        return;
    }
    perform_action(action);
}

static char slim_executable[PATH_MAX];
#ifdef _WIN32
static char * * slim_utf8_argv;
static int slim_utf8_argc;
static void free_main_args(void) {
    for (int i = 0; i < slim_utf8_argc; i++) free(slim_utf8_argv[i]);
    free(slim_utf8_argv);
}

static void unicode_main_args(int * argc, char * * * argv) {
    HMODULE shell = LoadLibraryW(L"shell32.dll");
    if (!shell) return;
    typedef LPWSTR * (WINAPI * ParseArgs)(LPCWSTR, int *);
    FARPROC symbol = GetProcAddress(shell, "CommandLineToArgvW");
    ParseArgs parse = NULL;
    memcpy(& parse, & symbol, sizeof(parse));
    int count = 0;
    LPWSTR * wide = parse ? parse(GetCommandLineW(), & count) : NULL;
    if (!wide) {
        FreeLibrary(shell);
        return;
    }
    slim_utf8_argv = mem((size_t)(count + 1) * sizeof(char *));
    slim_utf8_argc = count;
    for (int i = 0; i < count; i++) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wide[i], - 1, NULL, 0, NULL, NULL);
        slim_utf8_argv[i] = mem((size_t) n);
        WideCharToMultiByte(CP_UTF8, 0, wide[i], - 1, slim_utf8_argv[i], n, NULL, NULL);
    }
    LocalFree(wide);
    FreeLibrary(shell);
    * argc = count;
    * argv = slim_utf8_argv;
    atexit(free_main_args);
}

#endif
#ifdef _WIN32
static void stop_program(void) {
    if (ed.child && !ed.stopping) {
        TerminateJobObject(ed.child_process.job, 130);
        ed.stopping = 1;
        setmessage("Stopping program...");
    }
}

static void start_program(void) {
    if (ed.child) {
        setmessage("A program is already running. Use Stop.");
        return;
    }
    Parser p;
    if (!parse_source(& p, ed.text)) {
        console_append("Compilation error: ");
        console_append(p.error);
        console_append("\n");
        int line = atoi(p.error);
        if (line > 0 && line <= ed.nlines) {
            ed.cur = ed.anchor = ed.lines[line - 1];
            ensure_visible();
        }
        parser_free(& p);
        return;
    }
    parser_free(& p);
    if (!temp_directory(ed.run_dir, sizeof(ed.run_dir), "slim-run")) {
        setmessage("Cannot create a working directory.");
        return;
    }
    char source[PATH_MAX + 32], binary[PATH_MAX + 32];
    snprintf(source, sizeof(source), "%s/source.sb", ed.run_dir);
    snprintf(binary, sizeof(binary), "%s/program.exe", ed.run_dir);
    FILE * f = slim_fopen(source, "wb");
    int ok = f && fwrite(ed.text, 1, ed.len, f) == ed.len;
    if (f && fclose(f)) ok = 0;
    if (!ok) {
        remove_temp_tree(ed.run_dir);
        setmessage("Cannot start the program.");
        return;
    }
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE child_in = NULL, child_out = NULL;
    if (!CreatePipe(& child_in, & ed.child_in_handle, & sa, 0)) {
        remove_temp_tree(ed.run_dir);
        return;
    }
    if (!CreatePipe(& ed.child_out_handle, & child_out, & sa, 0)) {
        CloseHandle(child_in);
        CloseHandle(ed.child_in_handle);
        remove_temp_tree(ed.run_dir);
        return;
    }
    SetHandleInformation(ed.child_in_handle, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(ed.child_out_handle, HANDLE_FLAG_INHERIT, 0);
    char * args[] = { slim_executable, "--worker-run", source, binary, NULL };
    ok = slim_spawn(args, child_in, child_out, & ed.child_process, 1);
    CloseHandle(child_in);
    CloseHandle(child_out);
    if (!ok) {
        CloseHandle(ed.child_in_handle);
        CloseHandle(ed.child_out_handle);
        remove_temp_tree(ed.run_dir);
        setmessage("Cannot start the program worker.");
        return;
    }
    ed.child = 1;
    ed.stopping = 0;
    ed.focus = 3;
    ed.completion = 0;
    console_append("\n--- Build and run ---\n");
    setmessage("Building / running. Click console to enter input.");
}

static void poll_program(void) {
    if (!ed.child) return;
    DWORD available = 0;
    char b[4096];
    size_t drained = 0;
    while (drained < 65536 && PeekNamedPipe(ed.child_out_handle, NULL, 0, NULL, & available, NULL) && available) {
        DWORD n = 0;
        if (!ReadFile(ed.child_out_handle, b, available < sizeof(b) - 1 ? available :(DWORD) sizeof(b) - 1, & n, NULL) || !n) break;
        b[n] = 0;
        console_append(b);
        drained += n;
    }
    if (WaitForSingleObject(ed.child_process.process, 0) == WAIT_OBJECT_0) {
        /* Drain once more on the next frame after the process has stopped. */
        if (!ed.stopping) {
            ed.stopping = 2;
            return;
        }
        if (available) return;
        int rc = slim_wait_process(& ed.child_process);
        CloseHandle(ed.child_in_handle);
        CloseHandle(ed.child_out_handle);
        ed.child = ed.stopping = 0;
        char message[128];
        snprintf(message, sizeof(message), "\n--- Exit code: %d ---\n", rc);
        console_append(message);
        remove_temp_tree(ed.run_dir);
        setmessage("Program finished (%d).", rc);
    }
}

#else
static void stop_program(void) {
    if (ed.child && !ed.stopping) {
        kill(- ed.child, SIGTERM);
        ed.stopping = 1;
        ed.stop_time = slim_ticks();
        setmessage("Stopping program...");
    }
}

static void start_program(void) {
    if (ed.child) {
        setmessage("A program is already running. Use Stop.");
        return;
    }
    Parser p;
    if (!parse_source(& p, ed.text)) {
        console_append("Compilation error: ");
        console_append(p.error);
        console_append("\n");
        int line = atoi(p.error);
        if (line > 0 && line <= ed.nlines) {
            ed.cur = ed.anchor = ed.lines[line - 1];
            ensure_visible();
        }
        parser_free(& p);
        setmessage("Compilation failed; see console.");
        return;
    }
    parser_free(& p);
    char dir[PATH_MAX];
    if (!temp_directory(dir, sizeof(dir), "slim-ide")) {
        setmessage("%s", strerror(errno));
        return;
    }
    snprintf(ed.run_dir, sizeof(ed.run_dir), "%s", dir);
    int in[2], out[2];
    if (pipe(in) < 0) {
        rmdir(dir);
        setmessage("pipe: %s", strerror(errno));
        return;
    }
    if (pipe(out) < 0) {
        close(in[0]);
        close(in[1]);
        rmdir(dir);
        setmessage("pipe: %s", strerror(errno));
        return;
    }
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0);
        dup2(in[0], 0);
        dup2(out[1], 1);
        dup2(out[1], 2);
        close(in[0]);
        close(in[1]);
        close(out[0]);
        close(out[1]);
        setenv("TMPDIR", dir, 1);
        setenv("SLIM_COLOR", "1", 1);
        char binary[PATH_MAX + 32];
        snprintf(binary, sizeof(binary), "%s/program", dir);
        int rc = compile_source(ed.text, binary, NULL, 0);
        if (rc) _exit(rc);
        execl(binary, binary,(char *) NULL);
        perror(binary);
        _exit(127);
    }
    close(in[0]);
    close(out[1]);
    if (pid < 0) {
        close(in[1]);
        close(out[0]);
        rmdir(dir);
        setmessage("fork: %s", strerror(errno));
        return;
    }
    setpgid(pid, pid);
    ed.child = pid;
    ed.child_in = in[1];
    ed.child_out = out[0];
    fcntl(ed.child_out, F_SETFL, fcntl(ed.child_out, F_GETFL) | O_NONBLOCK);
    fcntl(ed.child_in, F_SETFL, fcntl(ed.child_in, F_GETFL) | O_NONBLOCK);
    fcntl(ed.child_in, F_SETFD, FD_CLOEXEC);
    fcntl(ed.child_out, F_SETFD, FD_CLOEXEC);
    ed.stopping = 0;
    ed.focus = 3;
    ed.completion = 0;
    console_append("\033[0m\n--- Build and run ---\n");
    setmessage("Building / running. Click console to enter input.");
}

static void poll_program(void) {
    if (!ed.child) return;
    char b[4096];
    ssize_t n;
    size_t drained = 0;
    while (drained < 65536 && (n = read(ed.child_out, b, sizeof(b) - 1)) > 0) {
        b[n] = 0;
        console_append(b);
        drained += (size_t) n;
    }
    if (ed.stopping && (U32)(slim_ticks() - ed.stop_time) > 1000) kill(- ed.child, SIGKILL);
    int status;
    pid_t got = waitpid(ed.child, & status, WNOHANG);
    if (got == ed.child) {
        while ((n = read(ed.child_out, b, sizeof(b) - 1)) > 0) {
            b[n] = 0;
            console_append(b);
        }
        close(ed.child_out);
        close(ed.child_in);
        ed.child = 0;
        ed.stopping = 0;
        char message[128];
        snprintf(message, sizeof(message), "\n--- Exit code: %d ---\n", status_code(status));
        console_append(message);
        setmessage("Program finished (%d).", status_code(status));
        char path[PATH_MAX + 32];
        snprintf(path, sizeof(path), "%s/program", ed.run_dir);
        slim_unlink(path);
        remove_temp_tree(ed.run_dir);
    }
}

#endif
static void perform_action(int action) {
    if (file_busy()) {
        setmessage("Wait for the file dialog or export to finish.");
        return;
    }
    switch (action) {
        case 1 : new_document("", NULL);
        setmessage("New program.");
        break;
        case 2 : path_dialog(1);
        break;
        case 3 : case 4 : path_dialog(2);
        break;
        case 5 : restore_snapshot(0);
        break;
        case 6 : restore_snapshot(1);
        break;
        case 7 : start_program();
        break;
        case 8 : stop_program();
        break;
        case 9 : ed.quit = 1;
        break;
        case 10 : path_dialog(3);
        break;
    }
}

static void dialog_key(int key, int ctrl) {
    (void) ctrl;
    if (key == 27) {
        ed.dialog = 0;
        ed.dialog_after = 0;
        return;
    }
    if (ed.dialog != 3) return;
    if (key == 'n' || key == 'y') ed.suppress_text = 1;
    if (key == 'n') {
        int a = ed.dialog_after;
        ed.dialog = 0;
        ed.dialog_after = 0;
        perform_action(a);
    } else if (key == 'y') {
        ed.dialog = 0;
        path_dialog(2);
    }
}

/* Native file dialogs run outside the event loop. No path entry is drawn here.
 * While selecting a path the document is held stable; rendering, console and
 * running programs remain responsive. A cancelled dialog never changes state. */
typedef struct {
    int kind, after;
    char path[PATH_MAX], output[16384];
    size_t used;
#ifdef _WIN32
    HANDLE thread, event;
    SlimProcess process;
    HANDLE reader;
#else
    pid_t pid;
    int reader;
#endif
    char workdir[PATH_MAX];
    int result, exited, exit_code;
} NativeJob;
static NativeJob native_job;
static int file_busy(void) {
    return native_job.kind != 0;
}

#ifdef _WIN32
static DWORD WINAPI native_dialog_thread(LPVOID unused) {
    (void) unused;
    NativeJob * j = & native_job;
    wchar_t filename[32768];
    wchar_t * initial = slim_wide(j->path);
    filename[0] = 0;
    if (initial) {
        wcsncpy(filename, initial, 32767);
        filename[32767] = 0;
        free(initial);
    }
    OPENFILENAMEW of;
    ZeroMemory(& of, sizeof(of));
    of.lStructSize = sizeof(of);
    of.lpstrFile = filename;
    of.nMaxFile = 32768;
    of.lpstrTitle = j->kind == 1 ? L"Slim Basic - Open" : j->kind == 2 ? L"Slim Basic - Save" : L"Slim Basic - Export standalone program";
    of.lpstrFilter = j->kind == 3 ? L"Windows program (*.exe)\0*.exe\0\0" : L"Slim Basic program (*.sb)\0*.sb\0\0";
    of.lpstrDefExt = j->kind == 3 ? L"exe" : L"sb";
    of.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | (j->kind == 1 ? OFN_FILEMUSTEXIST : OFN_OVERWRITEPROMPT);
    BOOL ok = j->kind == 1 ? GetOpenFileNameW(& of) : GetSaveFileNameW(& of);
    if (ok) {
        if (WideCharToMultiByte(CP_UTF8, 0, filename, - 1, j->path, sizeof(j->path), NULL, NULL)) j->result = 0;
        else j->result = 2;
    } else j->result = CommDlgExtendedError() ? 2 : 1;
    SetEvent(j->event);
    return 0;
}

#else
static void exec_file_dialog(int kind, const char * path) {
    setenv("LANGUAGE", "en", 1);
    const char * title = kind == 1 ? "Slim Basic - Open" : kind == 2 ? "Slim Basic - Save" : "Slim Basic - Export standalone program";
    char initial[PATH_MAX + 16];
    snprintf(initial, sizeof(initial), "--filename=%.*s", PATH_MAX - 1, path);
    char * args[16];
    int n = 0;
    args[n++] = "zenity";
    args[n++] = "--file-selection";
    args[n++] = "--title";
    args[n++] = (char *) title;
    args[n++] = initial;
    args[n++] = kind == 3 ? "--file-filter=Linux program | *" : "--file-filter=Slim Basic (*.sb) | *.sb";
    if (kind != 1) {
        args[n++] = "--save";
        args[n++] = "--confirm-overwrite";
    }
    args[n] = NULL;
    execvp(args[0], args);
    int err = errno;
    if (err != ENOENT) {
        perror("zenity");
        _exit(126);
    }
    char * fallback[] = {
        "kdialog", "--title",(char *) title, kind == 1 ? "--getopenfilename" : "--getsavefilename",(char *) path, kind == 3 ? "Linux program (*)" : "Slim Basic (*.sb)", NULL
    };
    execvp(fallback[0], fallback);
    perror("Native file dialog: install zenity or kdialog");
    _exit(errno == ENOENT ? 127 : 126);
}

#endif
static void path_dialog(int action) {
    if (file_busy()) return;
    NativeJob * j = & native_job;
    memset(j, 0, sizeof(* j));
    j->kind = action;
    j->after = ed.dialog_after;
    ed.dialog_after = 0;
    ed.completion = ed.drag = 0;
    if (action == 3) {
        snprintf(j->path, sizeof(j->path), "program%s", SLIM_EXE);
    } else snprintf(j->path, sizeof(j->path), "%s", * ed.path ? ed.path : "program.sb");
#ifdef _WIN32
    j->event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (j->event) j->thread = CreateThread(NULL, 0, native_dialog_thread, NULL, 0, NULL);
    if (!j->thread) {
        if (j->event) CloseHandle(j->event);
        j->kind = 0;
        setmessage("Cannot start the system file dialog.");
        return;
    }
#else
    int output[2];
    if (pipe(output)) {
        j->kind = 0;
        setmessage("File dialog: %s", strerror(errno));
        return;
    }
    fflush(NULL);
    j->pid = fork();
    if (!j->pid) {
        setpgid(0, 0);
        dup2(output[1], 1);
        close(output[0]);
        close(output[1]);
        exec_file_dialog(action, j->path);
        _exit(127);
    }
    close(output[1]);
    if (j->pid < 0) {
        close(output[0]);
        j->kind = 0;
        setmessage("File dialog: %s", strerror(errno));
        return;
    }
    setpgid(j->pid, j->pid);
    j->reader = output[0];
    fcntl(j->reader, F_SETFL, fcntl(j->reader, F_GETFL) | O_NONBLOCK);
    fcntl(j->reader, F_SETFD, FD_CLOEXEC);
#endif
    setmessage("Choose a file in the system dialog, or Cancel to return.");
}

static int same_file(const char * a, const char * b) {
    if (!* a || !* b) return 0;
#ifdef _WIN32
    wchar_t * x = slim_wide(a), * y = slim_wide(b);
    HANDLE ha = x ? CreateFileW(x, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL) : INVALID_HANDLE_VALUE, hb = y ? CreateFileW(y, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL) : INVALID_HANDLE_VALUE;
    free(x);
    free(y);
    BY_HANDLE_FILE_INFORMATION ia, ib;
    int equal = ha != INVALID_HANDLE_VALUE && hb != INVALID_HANDLE_VALUE && GetFileInformationByHandle(ha, & ia) && GetFileInformationByHandle(hb, & ib) && ia.dwVolumeSerialNumber == ib.dwVolumeSerialNumber && ia.nFileIndexHigh == ib.nFileIndexHigh && ia.nFileIndexLow == ib.nFileIndexLow;
    if (ha != INVALID_HANDLE_VALUE) CloseHandle(ha);
    if (hb != INVALID_HANDLE_VALUE) CloseHandle(hb);
    return equal;
#else
    struct stat x, y;
    return !stat(a, & x) && !stat(b, & y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
#endif
}

static void start_export(const char * path) {
    if (same_file(path, ed.path) || same_file(path, slim_executable)) {
        setmessage("Choose a separate output file; the source and editor must be preserved.");
        return;
    }
    NativeJob * j = & native_job;
    memset(j, 0, sizeof(* j));
    j->kind = 4;
    snprintf(j->path, sizeof(j->path), "%s", path);
#ifdef _WIN32
    if (!temp_directory(j->workdir, sizeof(j->workdir), "slim-export")) {
        j->kind = 0;
        setmessage("Cannot create the export working directory.");
        return;
    }
    char source[PATH_MAX + 32];
    snprintf(source, sizeof(source), "%s/source.sb", j->workdir);
    FILE * f = slim_fopen(source, "wb");
    int ok = f && fwrite(ed.text, 1, ed.len, f) == ed.len;
    if (f && fclose(f)) ok = 0;
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE writer = NULL;
    if (!ok || !CreatePipe(& j->reader, & writer, & sa, 0)) {
        remove_temp_tree(j->workdir);
        j->kind = 0;
        setmessage("Cannot start the export.");
        return;
    }
    SetHandleInformation(j->reader, HANDLE_FLAG_INHERIT, 0);
    char * args[] = { slim_executable, "--build", source, "-o", j->path, NULL };
    ok = slim_spawn(args, GetStdHandle(STD_INPUT_HANDLE), writer, & j->process, 1);
    CloseHandle(writer);
    if (!ok) {
        CloseHandle(j->reader);
        remove_temp_tree(j->workdir);
        j->kind = 0;
        setmessage("Cannot start the export compiler worker.");
        return;
    }
#else
    int output[2];
    if (pipe(output)) {
        j->kind = 0;
        setmessage("Export: %s", strerror(errno));
        return;
    }
    fflush(NULL);
    j->pid = fork();
    if (!j->pid) {
        setpgid(0, 0);
        dup2(output[1], 1);
        dup2(output[1], 2);
        close(output[0]);
        close(output[1]);
        _exit(compile_source(ed.text, j->path, NULL, 1));
    }
    close(output[1]);
    if (j->pid < 0) {
        close(output[0]);
        j->kind = 0;
        setmessage("Export: %s", strerror(errno));
        return;
    }
    setpgid(j->pid, j->pid);
    j->reader = output[0];
    fcntl(j->reader, F_SETFL, fcntl(j->reader, F_GETFL) | O_NONBLOCK);
    fcntl(j->reader, F_SETFD, FD_CLOEXEC);
#endif
    console_append("\n--- Export standalone program ---\n");
    setmessage("Building standalone program. Compiler messages appear in the console.");
}

static void poll_native_job(void) {
    NativeJob * j = & native_job;
    if (!j->kind) return;
    int done = 0, rc = 1;
#ifdef _WIN32
    if (j->kind < 4) {
        if (WaitForSingleObject(j->event, 0) != WAIT_OBJECT_0) return;
        WaitForSingleObject(j->thread, INFINITE);
        CloseHandle(j->thread);
        CloseHandle(j->event);
        rc = j->result;
        done = 1;
    } else {
        DWORD available = 0;
        char b[4096];
        size_t drained = 0;
        while (drained < 65536 && PeekNamedPipe(j->reader, NULL, 0, NULL, & available, NULL) && available) {
            DWORD n = 0;
            if (!ReadFile(j->reader, b, available < sizeof(b) - 1 ? available :(DWORD) sizeof(b) - 1, & n, NULL) || !n) break;
            b[n] = 0;
            console_append(b);
            drained += n;
        }
        if (!j->exited && WaitForSingleObject(j->process.process, 0) == WAIT_OBJECT_0) {
            j->exited = 1;
            return;
        }
        if (j->exited && !available) {
            rc = slim_wait_process(& j->process);
            CloseHandle(j->reader);
            done = 1;
        }
    }
#else
    char b[4096];
    ssize_t n;
    size_t drained = 0;
    while (drained < 65536 && (n = read(j->reader, b, sizeof(b) - 1)) > 0) {
        b[n] = 0;
        drained += (size_t) n;
        if (j->kind == 4) console_append(b);
        else {
            size_t take = (size_t) n;
            if (j->used + take >= sizeof(j->output)) j->result = 2;
            else {
                memcpy(j->output + j->used, b, take);
                j->used += take;
                j->output[j->used] = 0;
            }
        }
    }
    int status;
    if (!j->exited) {
        pid_t got = waitpid(j->pid, & status, WNOHANG);
        if (got == j->pid) {
            j->exited = 1;
            j->exit_code = status_code(status);
        }
        return;
    }
    if (j->exited) {
        if (n > 0) return;
        rc = j->result ? j->result : j->exit_code;
        done = 1;
        close(j->reader);
        if (j->kind < 4) {
            size_t len = j->used;
            if (len && j->output[len - 1] == '\n') j->output[-- len] = 0;
            if (len && j->output[len - 1] == '\r') j->output[-- len] = 0;
            if (!len && !rc) rc = 1;
            if (len >= sizeof(j->path) || memchr(j->output, '\n', len)) rc = 2;
            else memcpy(j->path, j->output, len + 1);
        }
    }
#endif
    if (!done) return;
    int kind = j->kind, after = j->after;
    char path[PATH_MAX];
    memcpy(path, j->path, sizeof(path));
    path[sizeof(path) - 1] = 0;
    if (* j->workdir) remove_temp_tree(j->workdir);
    j->kind = 0;
    if (rc) {
        setmessage(kind == 4 ? "Export failed; see the console for details." : rc == 1 ? "Operation cancelled." : "Native file dialog unavailable. Linux requires zenity or kdialog.");
        return;
    }
    if (kind == 1) {
        char * text = readfile(path);
        if (!text) {
            setmessage("Open: %s", strerror(errno));
            return;
        }
        new_document(text, path);
        free(text);
        setmessage("Opened: %s", ed.path);
    } else if (kind == 2) {
        if (save_document(path) && after) perform_action(after);
    } else if (kind == 3) start_export(path);
    else setmessage("Standalone program exported: %s", path);
}

static void move_vertical(int delta, int shift) {
    int row = cursor_row();
    if (ed.goal < 0) ed.goal = cursor_col();
    row += delta;
    if (row < 0) row = 0;
    if (row >= ed.nlines) row = ed.nlines - 1;
    size_t at = ed.lines[row];
    int c = 0;
    while (ed.text[at] && ed.text[at] != '\n' && c < ed.goal) {
        c += ed.text[at] == '\t' ? 2 : 1;
        at = following(ed.text, at);
    }
    ed.cur = at;
    if (!shift) ed.anchor = at;
    ensure_visible();
    context_help();
}

static void editor_key(int key, int ctrl, int shift) {
    if (ctrl && key != ' ') ed.completion = 0;
    if (ctrl) {
        if (key == 'f') {
            ed.find_open = 1;
            ed.focus = 1;
            ed.completion = 0;
            return;
        }
        if (key == 's') {
            perform_action(shift ? 4 : 3);
            return;
        }
        if (key == 'o') {
            request_action(2);
            return;
        }
        if (key == 'n') {
            request_action(1);
            return;
        }
        if (key == 'z') {
            restore_snapshot(shift);
            return;
        }
        if (key == 'y') {
            restore_snapshot(1);
            return;
        }
        if (key == 'l') {
            ed.focus = 3;
            ed.completion = 0;
            return;
        }
        if (key == ' ') {
            complete_update(1);
            return;
        }
        if (key == 'a') {
            ed.anchor = 0;
            ed.cur = ed.len;
            ensure_visible();
            return;
        }
        if (key == 'c' || key == 'x') {
            size_t a = ed.cur < ed.anchor ? ed.cur : ed.anchor, b = ed.cur > ed.anchor ? ed.cur : ed.anchor;
            if (a != b) {
                char * s = mem(b - a + 1);
                memcpy(s, ed.text + a, b - a);
                sd.SetClipboardText(s);
                free(s);
                if (key == 'x') replace_range(a, b, "", 1);
            }
            return;
        }
        if (key == 'v') {
            char * s = sd.GetClipboardText();
            if (s) {
                insert(s);
                sd.Free(s);
            }
            return;
        }
    }
    if (ed.completion) {
        if (key == 27) {
            ed.completion = 0;
            return;
        }
        if (key == 13 || key == 9) {
            accept_completion();
            return;
        }
        if (key == 1073741906 || key == 1073741905) {
            ed.cs = (ed.cs + (key == 1073741906 ? - 1 : 1) + ed.cn) % ed.cn;
            ed.help = ed.suggestions[ed.cs];
            return;
        }
        ed.completion = 0;
    }
    if (key == 1073741906 || key == 1073741905) {
        move_vertical(key == 1073741906 ? - 1 : 1, shift);
        return;
    }
    if (key == 1073741899 || key == 1073741902) {
        move_vertical((key == 1073741899 ? - 1 : 1) * visible_rows(), shift);
        return;
    }
    ed.goal = - 1;
    if (key == 1073741904 || key == 1073741903) {
        if (!shift && ed.cur != ed.anchor && !ctrl) {
            ed.cur = key == 1073741904 ? (ed.cur < ed.anchor ? ed.cur : ed.anchor) :(ed.cur > ed.anchor ? ed.cur : ed.anchor);
        } else if (key == 1073741904) {
            ed.cur = previous(ed.text, ed.cur);
            if (ctrl) while (ed.cur && wordbyte((unsigned char) ed.text[ed.cur - 1])) ed.cur = previous(ed.text, ed.cur);
        } else {
            ed.cur = following(ed.text, ed.cur);
            if (ctrl) while (wordbyte((unsigned char) ed.text[ed.cur])) ed.cur = following(ed.text, ed.cur);
        }
        if (!shift) ed.anchor = ed.cur;
    } else if (key == 1073741898) {
        ed.cur = ctrl ? 0 : ed.lines[cursor_row()];
        if (!shift) ed.anchor = ed.cur;
    } else if (key == 1073741901) {
        if (ctrl) ed.cur = ed.len;
        else while (ed.text[ed.cur] && ed.text[ed.cur] != '\n') ed.cur = following(ed.text, ed.cur);
        if (!shift) ed.anchor = ed.cur;
    } else if (key == 8 || key == 127) {
        if (ed.cur != ed.anchor) insert("");
        else if (key == 8 && ed.cur) replace_range(previous(ed.text, ed.cur), ed.cur, "", 1);
        else if (key == 127 && ed.cur < ed.len) replace_range(ed.cur, following(ed.text, ed.cur), "", 1);
        ed.completion = 0;
    } else if (key == 9) insert("  ");
    else if (key == 13) {
        size_t begin = ed.lines[cursor_row()], n = 0;
        while (begin + n < ed.cur && ed.text[begin + n] == ' ' && n < 200) n++;
        char s[256];
        s[0] = '\n';
        memset(s + 1, ' ', n);
        s[n + 1] = 0;
        insert(s);
        ed.completion = 0;
    } else if (key == 27) {
        ed.find_open = 0;
        ed.focus = 0;
    }
    ensure_visible();
    context_help();
}

static void smallfield_key(char * s, int key, int ctrl) {
    size_t n = strlen(s);
    if (key == 8) {
        s[ctrl ? 0 : previous(s, n)] = 0;
    }
    if (ctrl && key == 'a') s[0] = 0;
}

static size_t console_escape(size_t at) {
    const char * s = ed.console;
    if ((unsigned char) s[at] != 27 || s[at + 1] != '[') return at;
    size_t end = at + 2;
    while (s[end] && ((unsigned char) s[end] < 0x40 || (unsigned char) s[end] > 0x7e)) end++;
    return s[end] ? end + 1 : end;
}

static void console_layout(void) {
    int cols = (ed.w - 28) / text_width();
    if (cols < 1) cols = 1;
    console_row_count = 1;
    console_rows[0] = 0;
    int col = 0;
    size_t at = 0;
    while (ed.console[at]) {
        size_t escaped = console_escape(at);
        if (escaped != at) {
            at = escaped;
            continue;
        }
        if (ed.console[at] == '\n') {
            at++;
            console_rows[console_row_count++] = at;
            col = 0;
            continue;
        }
        if (col >= cols) {
            console_rows[console_row_count++] = at;
            col = 0;
        }
        at = following(ed.console, at);
        col++;
    }
    console_rows[console_row_count] = at;
}

static int console_input_top(void) {
    return ed.h - 23 - (editor_font_size + 10);
}

static int console_visible_rows(void) {
    int n = (console_input_top() - 4 - (console_y() + 28)) / text_height();
    return n > 0 ? n : 1;
}

static int console_first_row(void) {
    int maximum = console_row_count - console_visible_rows();
    if (maximum < 0) maximum = 0;
    if (ed.console_scroll > maximum) ed.console_scroll = maximum;
    if (ed.console_scroll < 0) ed.console_scroll = 0;
    return maximum - ed.console_scroll;
}

static size_t console_point(int x, int y) {
    console_layout();
    int row = console_first_row() + (y - console_y() - 28) / text_height();
    if (y < console_y() + 28) row = console_first_row();
    if (row < 0) row = 0;
    if (row >= console_row_count) return strlen(ed.console);
    int target = (x - 14 + text_width() / 2) / text_width();
    if (target < 0) target = 0;
    size_t at = console_rows[row], end = console_rows[row + 1];
    int col = 0;
    while (at < end && ed.console[at] && ed.console[at] != '\n') {
        size_t escaped = console_escape(at);
        if (escaped != at) {
            at = escaped;
            continue;
        }
        if (col >= target) break;
        at = following(ed.console, at);
        col++;
    }
    return at;
}

static void copy_console_range(int all) {
    size_t a = ed.console_anchor, b = ed.console_cursor, len = strlen(ed.console);
    if (a > b) {
        size_t t = a;
        a = b;
        b = t;
    }
    if (all || a == b) {
        a = 0;
        b = len;
    }
    if (b > len) b = len;
    char * plain = mem(b - a + 1);
    size_t used = 0;
    for (size_t at = a; at < b;) {
        size_t escaped = console_escape(at);
        if (escaped != at) {
            at = escaped;
            continue;
        }
        plain[used++] = ed.console[at++];
    }
    plain[used] = 0;
    sd.SetClipboardText(plain);
    free(plain);
    setmessage(all || ed.console_anchor == ed.console_cursor ? "Console output copied." : "Selected console text copied.");
}

static void copy_console(void) {
    copy_console_range(0);
}

static void zoom_text(int delta) {
    editor_font_size += delta;
    if (editor_font_size < 12) editor_font_size = 12;
    if (editor_font_size > 36) editor_font_size = 36;
    ed.completion = 0;
    ensure_visible();
    setmessage("Editor and console text: %d px | Ctrl+0 resets zoom", editor_font_size);
}

static void key_event(int key, uint16_t mods) {
    int ctrl = (mods & 0xc0) != 0, shift = (mods & 3) != 0;
    if (ctrl && (key == '+' || key == '=' || key == 1073741911)) {
        zoom_text(2);
        return;
    }
    if (ctrl && (key == '-' || key == 1073741910)) {
        zoom_text(- 2);
        return;
    }
    if (ctrl && key == '0') {
        editor_font_size = 16;
        zoom_text(0);
        return;
    }
    if (ctrl && key == 'c' && (shift || ed.focus == 3 || ed.focus == 4)) {
        copy_console_range(shift);
        return;
    }
    if (ed.focus == 4 && ctrl && key == 'a') {
        ed.console_anchor = 0;
        ed.console_cursor = strlen(ed.console);
        return;
    }
    if (ed.focus == 4 && key == 27) {
        ed.console_anchor = ed.console_cursor = 0;
        ed.focus = 0;
        return;
    }
    if (ed.dialog) {
        dialog_key(key, ctrl);
        return;
    }
    if (file_busy()) {
        if (key == 1073741887) stop_program();
        return;
    }
    if (ctrl && key == 'e') {
        perform_action(10);
        return;
    }
    if (key == 1073741886) {
        start_program();
        return;
    }
    if (key == 1073741887) {
        stop_program();
        return;
    }
    if (ctrl && (key == 's' || key == 'o' || key == 'n' || key == 'f' || key == 'z' || key == 'y' || key == 'l')) {
        editor_key(key, ctrl, shift);
        return;
    }
    if (ed.focus == 1 || ed.focus == 2) {
        char * s = ed.focus == 1 ? ed.find : ed.replacement;
        if (key == 27) {
            ed.find_open = 0;
            ed.focus = 0;
        } else if (key == 9) ed.focus = ed.focus == 1 ? 2 : 1;
        else if (key == 13) {
            if (ed.focus == 1) find_next(shift);
            else if (ctrl) replace_all();
            else replace_one();
        } else if (ctrl && key == 'v') {
            char * c = sd.GetClipboardText();
            if (c) {
                snprintf(s, 512, "%s", c);
                sd.Free(c);
            }
        } else smallfield_key(s, key, ctrl);
        return;
    }
    if (ed.focus == 3) {
        if (key == 27) {
            ed.focus = 0;
            return;
        }
        if (key == 13) {
            if (ed.child) {
                char b[sizeof(ed.console_input) + 2];
                snprintf(b, sizeof(b), "%s\n", ed.console_input);
                int sent = 0;
#ifdef _WIN32
                DWORD got = 0;
                sent = WriteFile(ed.child_in_handle, b,(DWORD) strlen(b), & got, NULL) && got == strlen(b);
#else
                ssize_t got = write(ed.child_in, b, strlen(b));
                sent = got == (ssize_t) strlen(b);
#endif
                if (sent) {
                    console_append(b);
                    * ed.console_input = 0;
                } else setmessage("Cannot send console input: %s", strerror(errno));
            }
            return;
        }
        smallfield_key(ed.console_input, key, ctrl);
        return;
    }
    if (ed.focus == 4) return;
    editor_key(key, ctrl, shift);
}

static void text_event(const char * s) {
    if (ed.suppress_text) {
        ed.suppress_text = 0;
        return;
    }
    if (ed.dialog || file_busy() || ed.focus == 4) return;
    if (ed.focus == 0) {
        insert(s);
        complete_update(0);
    } else {
        char * field = ed.focus == 1 ? ed.find : ed.focus == 2 ? ed.replacement : ed.console_input;
        size_t cap = ed.focus == 3 ? sizeof(ed.console_input) : 512;
        if (strlen(field) + strlen(s) < cap) strcat(field, s);
    }
}

static size_t point_to_cursor(int x, int y) {
    int row = (y - editor_y()) / text_height() + ed.top;
    if (row < 0) row = 0;
    if (row >= ed.nlines) row = ed.nlines - 1;
    int col = (x - 60 + text_width() / 2) / text_width() + ed.left;
    if (col < 0) col = 0;
    size_t at = ed.lines[row];
    int c = 0;
    while (ed.text[at] && ed.text[at] != '\n' && c < col) {
        c += ed.text[at] == '\t' ? 2 : 1;
        at = following(ed.text, at);
    }
    return at;
}

static const char * toolbar_names[] = { "New", "Open", "Save", "Save As", "Run (F5)", "Stop", "Export" };
static const int toolbar_widths[] = { 56, 100, 80, 140, 140, 104, 90 };
static const int toolbar_actions[] = { 1, 2, 3, 4, 7, 8, 10 };
static int help_position(void) {
    for (size_t i = 0; i < LEN(methods); i++) if (ed.help == methods + i) return (int) i;
    for (size_t i = 0; i < LEN(properties); i++) if (ed.help == properties + i) return (int)(LEN(methods) + i);
    return 0;
}

static void help_step(int step) {
    int n = (int)(LEN(methods) + LEN(properties)), at = (help_position() + step + n) % n;
    ed.help = at < (int) LEN(methods) ? methods + at : properties + at - LEN(methods);
}

static void mouse_event(int x, int y, int pressed, int shift) {
    if (file_busy() && y < console_y()) return;
    if (ed.dialog) {
        if (pressed) {
            int x0 = ed.w / 2 - 230, y0 = ed.h / 2;
            if (y >= y0 + 5 && y < y0 + 39) {
                if (x >= x0 && x < x0 + 140) dialog_key('y', 0);
                else if (x >= x0 + 150 && x < x0 + 290) dialog_key('n', 0);
                else if (x >= x0 + 300 && x < x0 + 440) dialog_key(27, 0);
            }
        }
        return;
    }
    if (pressed && y >= console_y() && y < console_y() + 24 && x >= ed.w - 180) {
        copy_console();
        return;
    }
    if (!pressed) {
        ed.drag = 0;
        return;
    }
    if (ed.completion) {
        int n = ed.cn < 8 ? ed.cn : 8, start = ed.cs >= n ? ed.cs - n + 1 : 0, cx = 60 + (cursor_col() - ed.left) * text_width(), cy = editor_y() + (cursor_row() - ed.top + 1) * text_height();
        if (cx + 324 > editor_width()) cx = editor_width() - 324;
        if (cx < 56) cx = 56;
        if (cy + n * 20 > console_y()) cy -= n * 20 + 20;
        if (x >= cx && x < cx + 324 && y >= cy + 2 && y < cy + 2 + n * 20) {
            ed.cs = start + (y - cy - 2) / 20;
            accept_completion();
            return;
        }
    }
    ed.completion = 0;
    if (y >= 8 && y < 51) {
        int bx = 14;
        for (size_t i = 0; i < LEN(toolbar_names); i++) {
            if (x >= bx && x < bx + toolbar_widths[i]) {
                request_action(toolbar_actions[i]);
                return;
            }
            bx += toolbar_widths[i] + 7;
        }
    }
    if (ed.find_open && y >= 77 && y < 117) {
        if (x < 270) ed.focus = 1;
        else if (x < 500) ed.focus = 2;
        else if (x < 580) find_next(1);
        else if (x < 684) find_next(0);
        else if (x < 774) replace_one();
        else if (x < 854) replace_all();
        else {
            ed.find_open = 0;
            ed.focus = 0;
        }
        return;
    }
    if (y >= console_y()) {
        if (y >= console_input_top() - 4) {
            ed.focus = 3;
            return;
        }
        if (y >= console_y() + 28) {
            ed.focus = 4;
            size_t at = console_point(x, y);
            if (!shift) ed.console_anchor = at;
            ed.console_cursor = at;
            ed.drag = 2;
        }
        return;
    }
    if (x >= editor_width()) {
        ed.focus = 0;
        if (y >= editor_y() + 12 && y < editor_y() + 44) {
            if (x < editor_width() + 60) help_step(- 1);
            else if (x > ed.w - 65) help_step(1);
        }
        return;
    }
    if (y >= editor_y()) {
        ed.focus = 0;
        ed.cur = point_to_cursor(x, y);
        if (!shift) ed.anchor = ed.cur;
        ed.drag = 1;
        ed.goal = - 1;
        ensure_visible();
        context_help();
    }
}

static void button(int x, int y, int w, const char * title, int active) {
    box(x, y, w, 34, active ? 0xd7eddf : 0xffffff);
    outline(x, y, w, 34, 0xb8d3c3);
    drawtext(x + 9, y + 9, title, active ? 0x18573c : 0x354e43);
}

static int classify_word(const char * s, size_t n) {
    char b[256];
    if (n >= sizeof(b)) return 0;
    memcpy(b, s, n);
    b[n] = 0;
    if (lookup(keywords, LEN(keywords), b)) return 1;
    if (lookup(methods, LEN(methods), b) || lookup(properties, LEN(properties), b)) return 2;
    return 0;
}

static void render_editor(void) {
    int ew = editor_width(), ey = editor_y(), rows = visible_rows();
    box(0, ey, ew, console_y() - ey, 0xffffff);
    box(0, ey, 50, console_y() - ey, 0xf0f5fa);
    Rect clip = { 0, ey, ew, console_y() - ey };
    sd.RenderSetClipRect(ir, & clip);
    size_t sa = ed.cur < ed.anchor ? ed.cur : ed.anchor, sb = ed.cur > ed.anchor ? ed.cur : ed.anchor;
    for (int rr = 0; rr < rows && ed.top + rr < ed.nlines; rr++) {
        int row = ed.top + rr, y = ey + rr * text_height(), col = 0;
        char ln[20];
        snprintf(ln, sizeof(ln), "%d", row + 1);
        for (size_t digit = 0; digit < strlen(ln); digit++) textglyph(44 - ((int) strlen(ln) - (int) digit) * text_width(), y,(unsigned char) ln[digit], 0x8292a4);
        size_t at = ed.lines[row];
        int in_string = 0, comment = 0;
        size_t wordend = 0;
        U32 wordcolor = 0x26384a;
        while (at < ed.len && ed.text[at] != '\n') {
            size_t n;
            unsigned cp = utf8(ed.text + at, & n);
            U32 c = 0x26384a;
            if (cp == '\'' && !in_string) comment = 1;
            if (comment) c = 0x39834a;
            else if (cp == '"') {
                c = 0xa04428;
                in_string = !in_string;
            } else if (in_string) c = 0xa04428;
            else if (isdigit((unsigned char) cp) && cp < 128) c = 0x9b326f;
            else if (wordbyte((unsigned char) ed.text[at])) {
                if (at >= wordend) {
                    wordend = at;
                    while (wordbyte((unsigned char) ed.text[wordend])) wordend++;
                    int k = classify_word(ed.text + at, wordend - at);
                    wordcolor = k == 1 ? 0x245ac0 : k == 2 ? 0x187b86 : 0x26384a;
                }
                c = wordcolor;
            }
            int width = cp == '\t' ? 2 * text_width() : text_width(), x = 60 + (col - ed.left) * text_width();
            if (x + width >= 56 && x < ew) {
                if (match_at(at)) box(x, y,(int) strlen(ed.find) * text_width(), text_height(), 0xffe7a0);
                if (at >= sa && at < sb) box(x, y, width, text_height(), 0xb7d8fb);
                if (cp != '\t') textglyph(x, y, cp, c);
            }
            col += cp == '\t' ? 2 : 1;
            at += n;
        }
    }
    if (ed.focus == 0 && (sd.GetTicks() / 500) % 2 == 0) {
        int row = cursor_row();
        int x = 60 + (cursor_col() - ed.left) * text_width(), y = ey + (row - ed.top) * text_height();
        if (x >= 56) {
            box(x, y, 2, editor_font_size + 1, 0x193f68);
        }
    }
    sd.RenderSetClipRect(ir, NULL);
    if (ed.completion && ed.cn && ed.focus == 0) {
        int n = ed.cn < 8 ? ed.cn : 8, start = ed.cs >= n ? ed.cs - n + 1 : 0, x = 60 + (cursor_col() - ed.left) * text_width(), y = ey + (cursor_row() - ed.top + 1) * text_height(), w = 324;
        if (x + w > ew) x = ew - w;
        if (x < 56) x = 56;
        if (y + n * 20 > console_y()) y -= n * 20 + 20;
        box(x, y, w, n * 20 + 4, 0xf6fbff);
        outline(x, y, w, n * 20 + 4, 0x7da1c5);
        for (int i = 0; i < n; i++) {
            int k = start + i;
            if (k == ed.cs) box(x + 2, y + 2 + i * 20, w - 4, 20, 0xc2def7);
            drawtext(x + 7, y + 4 + i * 20, ed.suggestions[k]->name, 0x194c70);
        }
    }
}

static int console_sgr(const char * * sp, U32 * c) {
    const char * s = * sp;
    if (s[0] != '\033' || s[1] != '[') return 0;
    int n = 0, r, g, b;
    if (sscanf(s, "\033[38;2;%d;%d;%dm%n", & r, & g, & b, & n) == 3 && n > 0) {
        * c = ((U32)(r & 255) << 16) | ((U32)(g & 255) << 8) | (U32)(b & 255);
        * sp = s + n;
        return 1;
    }
    if (!strncmp(s, "\033[0m", 4)) {
        * c = 0xd5ebf9;
        * sp = s + 4;
        return 1;
    }
    return 0;
}

static void render_console(void) {
    int cy = console_y();
    box(0, cy, ed.w, 190, 0x152b3f);
    box(0, cy, ed.w, 24, 0xdce8f2);
    drawtext(14, cy + 4, "OUTPUT | Drag to select | Ctrl+C copy | Ctrl+L input", 0x304e67);
    box(ed.w - 180, cy, 180, 24, 0xb8d5ea);
    drawtext(ed.w - 173, cy + 4, "Copy selection/all", 0x173e60);
    console_layout();
    int first = console_first_row(), rows = console_visible_rows();
    size_t a = ed.console_anchor, b = ed.console_cursor;
    if (a > b) {
        size_t t = a;
        a = b;
        b = t;
    }
    U32 colorv = 0xd5ebf9;
    for (const char * prefix = ed.console; prefix < ed.console + console_rows[first];) {
        if (console_sgr(& prefix, & colorv)) continue;
        prefix++;
    }
    Rect clip = {
        10, cy + 28, ed.w - 20, console_input_top() - 4 - (cy + 28)
    };
    sd.RenderSetClipRect(ir, & clip);
    for (int row = first; row < console_row_count && row < first + rows; row++) {
        int x = 14, y = cy + 28 + (row - first) * text_height();
        size_t at = console_rows[row], end = console_rows[row + 1];
        while (at < end && ed.console[at] && ed.console[at] != '\n') {
            const char * cursor = ed.console + at;
            if (console_sgr(& cursor, & colorv)) {
                at = (size_t)(cursor - ed.console);
                continue;
            }
            size_t escaped = console_escape(at);
            if (escaped != at) {
                at = escaped;
                continue;
            }
            size_t used;
            unsigned cp = utf8(ed.console + at, & used);
            if (at >= a && at < b) box(x, y, text_width(), text_height(), 0x35658a);
            textglyph(x, y, cp, colorv);
            x += text_width();
            at += used;
        }
        if (at < end && ed.console[at] == '\n' && at >= a && at < b) box(x, y, text_width(), text_height(), 0x35658a);
    }
    sd.RenderSetClipRect(ir, NULL);
    int input_y = console_input_top();
    box(10, input_y, ed.w - 20, editor_font_size + 6, ed.focus == 3 ? 0x2c4b63 : 0x213b50);
    Rect input_clip = { 14, input_y, ed.w - 28, editor_font_size + 6 };
    sd.RenderSetClipRect(ir, & input_clip);
    textglyph(17, input_y + 3, '>', 0x85c8f2);
    int input_x = 17 + 2 * text_width();
    const char * input = ed.console_input;
    int columns = 0;
    for (const char * at = input; * at;) {
        size_t n;
        utf8(at, & n);
        at += n;
        columns++;
    }
    int fit = (ed.w - input_x - 18) / text_width();
    for (int skip = columns - fit; skip > 0 && * input; skip--) input += following(input, 0);
    while (* input) {
        size_t n;
        unsigned cp = utf8(input, & n);
        input += n;
        textglyph(input_x, input_y + 3, cp, 0xffffff);
        input_x += text_width();
    }
    sd.RenderSetClipRect(ir, NULL);
}

static void mouse_motion(int x, int y) {
    if (ed.drag == 1) {
        ed.cur = point_to_cursor(x, y);
        ensure_visible();
    } else if (ed.drag == 2) {
        if (y < console_y() + 28) ed.console_scroll++;
        else if (y >= console_input_top() - 4 && ed.console_scroll > 0) ed.console_scroll--;
        ed.console_cursor = console_point(x, y);
    }
}

static void wheel_event(int amount, int ctrl, int mouse_y) {
    if (ctrl) {
        zoom_text(amount > 0 ? 2 : amount < 0 ? - 2 : 0);
        return;
    }
    if (mouse_y >= console_y()) {
        ed.console_scroll += amount * 3;
        console_layout();
        console_first_row();
        if (ed.drag == 2) {
            int x, y;
            sd.GetMouseState(& x, & y);
            ed.console_cursor = console_point(x, y);
        }
    } else {
        ed.top -= amount * 3;
        if (ed.top < 0) ed.top = 0;
        if (ed.top >= ed.nlines) ed.top = ed.nlines - 1;
    }
}

static void render_ide(void) {
    ink(0xf0f6f2);
    sd.RenderClear(ir);
    int bx = 14;
    for (size_t i = 0; i < LEN(toolbar_names); i++) {
        button(bx, 9, toolbar_widths[i], toolbar_names[i], i == 4 || i == 6);
        bx += toolbar_widths[i] + 7;
    }
    char title[PATH_MAX + 16];
    snprintf(title, sizeof(title), "%s%s", * ed.path ? ed.path : "Untitled.sb", isdirty() ? " *" : "");
    box(0, 56, editor_width(), 20, 0xd6e5f2);
    drawtext(16, 58, title, 0x294d70);
    if (ed.find_open) {
        box(0, 77, ed.w, 44, 0xe9f1f8);
        drawtext(10, 82, "Find", 0x49617a);
        box(80, 77, 180, 31, 0xffffff);
        outline(80, 77, 180, 31, ed.focus == 1 ? 0x347eb5 : 0xb1c6d7);
        drawtext(85, 85, ed.find, 0x203d58);
        drawtext(276, 82, ">", 0x49617a);
        box(300, 77, 190, 31, 0xffffff);
        outline(300, 77, 190, 31, ed.focus == 2 ? 0x347eb5 : 0xb1c6d7);
        drawtext(305, 85, ed.replacement, 0x203d58);
        button(510, 77, 68, "Prev", 0);
        button(584, 77, 96, "Next", 0);
        button(690, 77, 80, "Replace", 0);
        button(780, 77, 70, "All", 0);
        button(860, 77, 45, "X", 0);
    }
    render_editor();
    int hx = editor_width() + 1, hy = editor_y();
    box(hx, hy, 323, console_y() - hy, 0xf1f7f3);
    Rect helpclip = { hx, hy, 323, console_y() - hy };
    sd.RenderSetClipRect(ir, & helpclip);
    button(hx + 12, hy + 12, 38, "<", 0);
    button(ed.w - 50, hy + 12, 38, ">", 0);
    drawtext(hx + 66, hy + 22, "COMMAND GUIDE", 0x245747);
    if (ed.help) {
        wraptext(hx + 18, hy + 65, 286, ed.help->name, 0x19644b);
        wraptext(hx + 18, hy + 111, 286, ed.help->help, 0x354e43);
        if (* ed.help->example) {
            drawtext(hx + 18, hy + 215, "Try it:", 0x245747);
            box(hx + 12, hy + 242, 298, 135, 0xe2eee6);
            Rect codeclip = { hx + 16, hy + 246, 290, 127 };
            sd.RenderSetClipRect(ir, & codeclip);
            wraptext(hx + 20, hy + 252, 282, ed.help->example, 0x214d40);
            sd.RenderSetClipRect(ir, & helpclip);
        }
    } else wraptext(hx + 18, hy + 70, 286, "Start with:\nTextWindow.WriteLine(\"Hello!\")\n\nMove the cursor to a command to see its description and example.\n\nUse < and > to browse the commands.", 0x354e43);
    sd.RenderSetClipRect(ir, NULL);
    render_console();
    box(0, ed.h - 23, ed.w, 23, 0xdce8f2);
    char status[1024];
    snprintf(status, sizeof(status), "Ln %d, Col %d   |   %s", cursor_row() + 1, cursor_col() + 1, ed.message);
    drawtext(12, ed.h - 19, status, 0x304f69);
    if (ed.dialog) {
        int x = ed.w / 2 - 250, y = ed.h / 2 - 85;
        box(x, y, 500, 150, 0xffffff);
        outline(x, y, 500, 150, 0xc5d9cf);
        drawtext(x + 20, y + 20, "Save your changes?", 0x24483e);
        drawtext(x + 20, y + 50, "Save before continuing this operation.", 0x536c64);
        button(x + 20, y + 90, 140, "Save (Y)", 1);
        button(x + 170, y + 90, 140, "Discard (N)", 0);
        button(x + 320, y + 90, 140, "Cancel (Esc)", 0);
    }
    sd.RenderPresent(ir);
}

static const char * test_image_path;
static int await_program_output(const char * needle, U32 timeout) {
    U32 start = sd.GetTicks();
    while (ed.child && (U32)(sd.GetTicks() - start) < timeout) {
        poll_program();
        if (needle && strstr(ed.console, needle)) return 1;
        sd.Delay(5);
    }
    return needle ? strstr(ed.console, needle) != NULL : ed.child == 0;
}

static int ide_test(void) {
    strcpy(ed.console, "error: test diagnostic\n");
    key_event('c', 0xc3);
    char * clip = sd.GetClipboardText();
    int clip_ok = clip && strstr(clip, "test diagnostic");
    if (clip) sd.Free(clip);
    if (!clip_ok) return 26;
    new_document("initial", NULL);
    insert("changed");
    request_action(1);
    if (ed.dialog != 3) return 22;
    key_event('n', 0);
    text_event("n");
    if (* ed.text) return 23;
    new_document("TextWindow.WriteLine(\"Hello\")\n", NULL);
    ed.cur = ed.anchor = ed.len;
    insert("x = 1\n");
    if (!strstr(ed.text, "x = 1")) return 1;
    key_event('z', 0xc0);
    if (strstr(ed.text, "x = 1")) return 2;
    key_event('y', 0xc0);
    if (!strstr(ed.text, "x = 1")) return 3;
    strcpy(ed.find, "x = 1");
    strcpy(ed.replacement, "x = 2");
    replace_all();
    if (!strstr(ed.text, "x = 2")) return 4;
    ed.cur = ed.anchor = ed.len;
    insert("GraphicsWindow.Dra");
    complete_update(0);
    if (!ed.cn) return 5;
    for (int choice = 0; choice < ed.cn; choice++) if (eq(ed.suggestions[choice]->name, "GraphicsWindow.DrawLine")) ed.cs = choice;
    accept_completion();
    if (!strstr(ed.text, "GraphicsWindow.DrawLine")) return 6;
    new_document("one two one\n", NULL);
    strcpy(ed.find, "one");
    find_next(0);
    if (ed.anchor != 0) return 7;
    find_next(0);
    if (ed.anchor != 8) return 8;
    find_next(1);
    if (ed.anchor != 0) return 9;
    new_document("Unicode: caf\u00e9\n", NULL);
    ed.cur = ed.anchor = ed.len - 1;
    for (int i = 0; i < 3; i++) editor_key(1073741904, 0, 0);
    editor_key(1073741903, 0, 0);
    if (((unsigned char) ed.text[ed.cur] & 0xc0) == 0x80) return 10;
    char dir[PATH_MAX], file[PATH_MAX + 32];
    if (!temp_directory(dir, sizeof(dir), "slim-ui-test")) return 11;
    snprintf(file, sizeof(file), "%s/test.sb", dir);
    if (!save_document(file)) return 12;
    insert("!");
    if (!save_document(ed.path) || !* ed.path) return 13;
    char * saved = dupstr(ed.text);
    new_document("", NULL);
    char * loaded = readfile(file);
    if (!loaded) return 21;
    new_document(loaded, file);
    free(loaded);
    int mismatch = strcmp(ed.text, saved);
    free(saved);
    remove_temp_tree(dir);
    if (mismatch) return 14;
    new_document("TextWindow.Write(\"Name? \")\nname = TextWindow.Read()\nTextWindow.WriteLine(\"Hello \" + name)\n", NULL);
    * ed.console = 0;
    key_event(1073741886, 0);
    if (!await_program_output("Name? ", 20000)) return 15;
    text_event("Ada");
    key_event(13, 0);
    if (!await_program_output(NULL, 10000) || !strstr(ed.console, "Hello Ada")) return 16;
    new_document("TextWindow.WriteLine(\"RUNNING\")\nWhile \"True\"\n  TextWindow.WriteLine(\"stream\")\nEndWhile\n", NULL);
    * ed.console = 0;
    start_program();
    if (!await_program_output("RUNNING", 20000)) return 17;
    key_event(1073741887, 0);
    if (!await_program_output(NULL, 5000)) return 18;
    start_program();
    stop_program();
    if (!await_program_output(NULL, 5000)) return 24;
    if (slim_access(ed.run_dir, F_OK) == 0) return 25;
    new_document("' Native Slim Basic - hello!\nGraphicsWindow.BackgroundColor = \"SteelBlue\"\nFor i = 1 To 12\n  Turtle.Move(80)\n  Turtle.Turn(150)\nEndFor\n", NULL);
    ed.cur = ed.anchor = ed.len;
    insert("GraphicsWindow.Dra");
    complete_update(0);
    ed.find_open = 1;
    strcpy(ed.find, "Turtle");
    strcpy(ed.replacement, "Turtle");
    ed.help = & methods[6];
    render_ide();
    if (test_image_path) {
        U32 * pixels = mem((size_t) ed.w * ed.h * 4);
        if (sd.RenderReadPixels(ir, NULL, 0x16362004u, pixels, ed.w * 4)) {
            free(pixels);
            return 19;
        }
        FILE * f = slim_fopen(test_image_path, "wb");
        if (!f) {
            free(pixels);
            return 20;
        }
        fprintf(f, "P6\n%d %d\n255\n", ed.w, ed.h);
        for (int i = 0; i < ed.w * ed.h; i++) {
            fputc((pixels[i] >> 16) & 255, f);
            fputc((pixels[i] >> 8) & 255, f);
            fputc(pixels[i] & 255, f);
        }
        fclose(f);
        free(pixels);
    }
    return 0;
}

static int ide(const char * path, int test) {
    if (!sdl_load()) {
        fputs("SDL2 runtime missing. Linux: libsdl2-2.0-0; Windows: SDL2.dll\n", stderr);
        return 1;
    }
    if (sd.Init(0x20u) != 0) {
        fprintf(stderr, "SDL2: %s\n", sd.GetError());
        return 1;
    }
    iw = sd.CreateWindow("Slim Basic", 0x2fff0000, 0x2fff0000, 1200, 800, 0x24u);
    if (!iw) {
        fprintf(stderr, "SDL2: %s\n", sd.GetError());
        sd.Quit();
        return 1;
    }
    ir = sd.CreateRenderer(iw, - 1, 1);
    if (!ir) fatal("SDL renderer: %s", sd.GetError());
    memset(& ed, 0, sizeof(ed));
    ed.w = 1200;
    ed.h = 800;
    ed.goal = - 1;
#ifndef _WIN32
    ed.child_in = ed.child_out = - 1;
#endif
    ed.text = dupstr("");
    ed.saved = dupstr("");
    reindex();
    if (path) {
        char * s = readfile(path);
        if (s) {
            new_document(s, path);
            free(s);
        } else setmessage("Open: %s", strerror(errno));
    } else new_document("' Welcome to Slim Basic! Run: F5\nTextWindow.Write(\"What is your name? \")\nname = TextWindow.Read()\nTextWindow.WriteLine(\"Hello, \" + name + \"!\")\n", NULL);
    ed.help = lookup(methods, LEN(methods), "TextWindow.WriteLine");
    setmessage("F5: Run | Ctrl+Space: Complete | Ctrl+E: Export | Ctrl+ +/-: Zoom");
    sd.StartTextInput();
    int rc = 0;
    if (test) {
        rc = ide_test();
        render_ide();
        ed.quit = 1;
        printf("IDE self-test: %s (%d)\n", rc ? "FAILED" : "OK", rc);
    }
    while (!ed.quit) {
        Event e;
        while (sd.PollEvent(& e)) {
            if (e.type == 0x100u) request_action(9);
            else if (e.type == 0x200u) {
                if (e.window.event == 14) request_action(9);
                if (e.window.event == 5 || e.window.event == 6) {
                    ed.w = e.window.data1;
                    ed.h = e.window.data2;
                    if (ed.w < 1100 || ed.h < 760) {
                        if (ed.w < 1100) ed.w = 1100;
                        if (ed.h < 760) ed.h = 760;
                        sd.SetWindowSize(iw, ed.w, ed.h);
                    }
                    ensure_visible();
                }
            } else if (e.type == 0x300u) key_event(e.key.keysym.sym, e.key.keysym.mod);
            else if (e.type == 0x303u) text_event(e.text.text);
            else if (e.type == 0x401u) mouse_event(e.button.x, e.button.y, 1, 0);
            else if (e.type == 0x402u) mouse_event(e.button.x, e.button.y, 0, 0);
            else if (e.type == 0x400u && ed.drag) mouse_motion(e.motion.x, e.motion.y);
            else if (e.type == 0x403u) {
                int mx, my;
                sd.GetMouseState(& mx, & my);
                wheel_event(e.wheel.y,(sd.GetModState() & 0xc0) != 0, my);
            }
        }
        poll_program();
        poll_native_job();
        render_ide();
        sd.Delay(16);
    }
#ifdef _WIN32
    if (ed.child) {
        TerminateJobObject(ed.child_process.job, 130);
        slim_wait_process(& ed.child_process);
        CloseHandle(ed.child_in_handle);
        CloseHandle(ed.child_out_handle);
        remove_temp_tree(ed.run_dir);
    }
#else
    if (ed.child) {
        kill(- ed.child, SIGTERM);
        kill(- ed.child, SIGKILL);
        waitchild(ed.child);
        close(ed.child_in);
        close(ed.child_out);
        char p[PATH_MAX + 32];
        snprintf(p, sizeof(p), "%s/program", ed.run_dir);
        slim_unlink(p);
        remove_temp_tree(ed.run_dir);
    }
#endif
    sd.StopTextInput();
    free_snapshots(ed.undo, & ed.nu);
    free_snapshots(ed.redo, & ed.nr);
    free(ed.text);
    free(ed.saved);
    free(ed.lines);
    sd.DestroyRenderer(ir);
    sd.DestroyWindow(iw);
    sd.Quit();
    slim_dlclose(sd.lib);
    memset(& sd, 0, sizeof(sd));
    return rc;
}
