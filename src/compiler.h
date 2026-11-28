/* Slim Basic lexer, AST validation and native C emission. */
typedef struct Pool {
    void * p;
    struct Pool * next;
} Pool;
typedef struct {
    int kind, line, col;
    char * s;
    double n;
} Token;
enum {
    T_EOF = 256, T_NL, T_ID, T_NUM, T_STR, T_LE, T_GE, T_NE
};
enum {
    E_NUM = 1, E_STR, E_VAR, E_PROP, E_INDEX, E_CALL, E_BINARY, E_UNARY, S_ASSIGN, S_EXPR, S_IF, S_WHILE, S_FOR, S_GOTO, S_LABEL, S_SUB
};
typedef struct Node {
    int kind, line, id;
    char * s;
    double n;
    struct Node * a, * b, * c, * body, * other, * next;
} Node;
typedef struct {
    Token * t;
    size_t nt, cap, pos;
    Pool * pool;
    Node * root, * subs;
    int failed, expr_depth, nodes;
    char error[1024];
    jmp_buf bail;
    const char * source;
} Parser;
static void * pa(Parser * p, size_t n) {
    void * v = mem(n);
    Pool * a = mem(sizeof(Pool));
    a->p = v;
    a->next = p->pool;
    p->pool = a;
    return v;
}

static char * pstr(Parser * p, const char * s, size_t n) {
    char * v = pa(p, n + 1);
    memcpy(v, s, n);
    return v;
}

static void parse_error(Parser * p, int line, int col, const char * fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char b[800];
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    snprintf(p->error, sizeof(p->error), "%d:%d: %s", line, col, b);
    p->failed = 1;
    longjmp(p->bail, 1);
}

static Token * tok(Parser * p) {
    return & p->t[p->pos];
}

static int iskw(Parser * p, const char * s) {
    return tok(p)->kind == T_ID && eq(tok(p)->s, s);
}

static int parser_accept(Parser * p, int kind) {
    if (tok(p)->kind != kind) return 0;
    p->pos++;
    return 1;
}

static int kw(Parser * p, const char * s) {
    if (!iskw(p, s)) return 0;
    p->pos++;
    return 1;
}

static void expect(Parser * p, int kind, const char * desc) {
    if (!parser_accept(p, kind)) parse_error(p, tok(p)->line, tok(p)->col, "Expected %s, found '%s'", desc, tok(p)->s);
}

static void expectkw(Parser * p, const char * s) {
    if (!kw(p, s)) parse_error(p, tok(p)->line, tok(p)->col, "Expected %s", s);
}

static void addtok(Parser * p, int kind, const char * s, size_t n, int line, int col, double val) {
    if (p->nt == p->cap) {
        p->cap = p->cap ? p->cap * 2 : 256;
        Token * t = realloc(p->t, p->cap * sizeof(Token));
        if (!t) fatal("Out of memory");
        p->t = t;
    }
    p->t[p->nt++] = (Token) {
        kind, line, col, pstr(p, s, n), val
    };
}

static void lex(Parser * p, const char * s) {
    int line = 1, col = 1;
    size_t i = 0;
    if ((unsigned char) s[0] == 0xef && (unsigned char) s[1] == 0xbb && (unsigned char) s[2] == 0xbf) i = 3;
    while (s[i]) {
        unsigned char c = (unsigned char) s[i];
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            col++;
            continue;
        }
        if (c == '\'') {
            while (s[i] && s[i] != '\n') {
                i++;
                col++;
            }
            continue;
        }
        if (c == '\n') {
            addtok(p, T_NL, "\\n", 2, line, col, 0);
            i++;
            line++;
            col = 1;
            continue;
        }
        int startcol = col;
        size_t start = i;
        if (isalpha(c) || c == '_' || c >= 128) {
            i++;
            col++;
            while (isalnum((unsigned char) s[i]) || s[i] == '_' || (unsigned char) s[i] >= 128) {
                i++;
                col++;
            }
            addtok(p, T_ID, s + start, i - start, line, startcol, 0);
            continue;
        }
        if (isdigit(c) || (c == '.' && isdigit((unsigned char) s[i + 1]))) {
            char * end;
            errno = 0;
            double n = strtod(s + i, & end);
            if (errno || !isfinite(n)) parse_error(p, line, col, "Invalid number");
            i = (size_t)(end - s);
            col += (int)(i - start);
            addtok(p, T_NUM, s + start, i - start, line, startcol, n);
            continue;
        }
        if (c == '"') {
            i++;
            col++;
            size_t remaining = strcspn(s + i, "\n");
            char * b = pa(p, remaining + 1);
            size_t z = 0;
            int closed = 0;
            while (s[i] && s[i] != '\n') {
                if (s[i] == '"') {
                    if (s[i + 1] == '"') {
                        b[z++] = '"';
                        i += 2;
                        col += 2;
                        continue;
                    }
                    i++;
                    col++;
                    closed = 1;
                    break;
                }
                b[z++] = s[i++];
                col++;
            }
            if (!closed) parse_error(p, line, startcol, "Unterminated string");
            addtok(p, T_STR, b, z, line, startcol, 0);
            continue;
        }
        int k = c;
        size_t n = 1;
        if (c == '<' && s[i + 1] == '=') {
            k = T_LE;
            n = 2;
        } else if (c == '>' && s[i + 1] == '=') {
            k = T_GE;
            n = 2;
        } else if (c == '<' && s[i + 1] == '>') {
            k = T_NE;
            n = 2;
        } else if (!strchr("+-*/=<>()[].,:", c)) parse_error(p, line, col, "Unexpected character 0x%02x", c);
        addtok(p, k, s + i, n, line, col, 0);
        i += n;
        col += (int) n;
    }
    addtok(p, T_NL, "\\n", 2, line, col, 0);
    addtok(p, T_EOF, "end of file", 11, line, col, 0);
}

static Node * node(Parser * p, int kind, int line) {
    if (++ p->nodes > 200000) parse_error(p, line, 1, "AST node limit (200000)");
    Node * n = pa(p, sizeof(Node));
    n->kind = kind;
    n->line = line;
    return n;
}

static char * ident(Parser * p) {
    Token t = * tok(p);
    expect(p, T_ID, "identifier");
    return t.s;
}

static char * qualified(Parser * p) {
    char * s = ident(p);
    if (parser_accept(p, '.')) {
        char * b = ident(p);
        size_t n = strlen(s) + strlen(b) + 2;
        char * c = pa(p, n);
        snprintf(c, n, "%s.%s", s, b);
        return c;
    }
    return s;
}

static Node * expr(Parser * p, int minprec);
static Node * primary(Parser * p) {
    Token t = * tok(p);
    Node * n = NULL;
    if (parser_accept(p, T_NUM)) {
        n = node(p, E_NUM, t.line);
        n->n = t.n;
    } else if (parser_accept(p, T_STR)) {
        n = node(p, E_STR, t.line);
        n->s = t.s;
    } else if (parser_accept(p, '(')) {
        n = expr(p, 1);
        expect(p, ')', "')'");
    } else if (t.kind == '-' || t.kind == '+' || iskw(p, "Not")) {
        p->pos++;
        n = node(p, E_UNARY, t.line);
        n->s = t.s;
        n->a = expr(p, eq(t.s, "Not") ? 3 : 6);
    } else if (t.kind == T_ID) {
        char * name = qualified(p);
        if (parser_accept(p, '(')) {
            n = node(p, E_CALL, t.line);
            n->s = name;
            Node * * tail = & n->a;
            if (!parser_accept(p, ')')) {
                do {
                    * tail = expr(p, 1);
                    tail = & (* tail)->next;
                }
                while (parser_accept(p, ','));
                expect(p, ')', "')'");
            }
        } else {
            n = node(p, strchr(name, '.') ? E_PROP : E_VAR, t.line);
            n->s = name;
        }
    } else parse_error(p, t.line, t.col, "Expected an expression, found '%s'", t.s);
    while (parser_accept(p, '[')) {
        Node * a = node(p, E_INDEX, t.line);
        a->a = n;
        a->b = expr(p, 1);
        expect(p, ']', "']'");
        n = a;
    }
    return n;
}

static int precedence(Token * t) {
    if (t->kind == T_ID) {
        if (eq(t->s, "or")) return 1;
        if (eq(t->s, "and")) return 2;
        return 0;
    }
    if (t->kind == '=' || t->kind == '<' || t->kind == '>' || t->kind == T_LE || t->kind == T_GE || t->kind == T_NE) return 3;
    if (t->kind == '+' || t->kind == '-') return 4;
    if (t->kind == '*' || t->kind == '/') return 5;
    return 0;
}

static Node * expr(Parser * p, int minprec) {
    if (++ p->expr_depth > 256) parse_error(p, tok(p)->line, tok(p)->col, "Expression nesting limit (256)");
    Node * a = primary(p);
    for (;;) {
        int prec = precedence(tok(p));
        if (prec < minprec || !prec) break;
        Token t = * tok(p);
        p->pos++;
        Node * b = node(p, E_BINARY, t.line);
        b->s = t.s;
        b->a = a;
        b->b = expr(p, prec + 1);
        a = b;
    }
    p->expr_depth--;
    return a;
}

static void eol(Parser * p) {
    expect(p, T_NL, "end of line");
    while (parser_accept(p, T_NL)) {
    };
}

static Node * block(Parser * p, int depth, int in_sub);
static Node * if_tail(Parser * p, int depth, int in_sub, int line) {
    Node * n = node(p, S_IF, line);
    n->a = expr(p, 1);
    expectkw(p, "Then");
    eol(p);
    n->body = block(p, depth + 1, in_sub);
    if (kw(p, "ElseIf")) {
        n->other = if_tail(p, depth, in_sub, tok(p)->line);
        return n;
    }
    if (kw(p, "Else")) {
        eol(p);
        n->other = block(p, depth + 1, in_sub);
    }
    expectkw(p, "EndIf");
    eol(p);
    return n;
}

static Node * statement(Parser * p, int depth, int in_sub) {
    Token t = * tok(p);
    Node * n;
    if (kw(p, "If")) return if_tail(p, depth, in_sub, t.line);
    if (kw(p, "While")) {
        n = node(p, S_WHILE, t.line);
        n->a = expr(p, 1);
        eol(p);
        n->body = block(p, depth + 1, in_sub);
        expectkw(p, "EndWhile");
        eol(p);
        return n;
    }
    if (kw(p, "For")) {
        n = node(p, S_FOR, t.line);
        n->s = ident(p);
        expect(p, '=', "'='");
        n->a = expr(p, 1);
        expectkw(p, "To");
        n->b = expr(p, 1);
        if (kw(p, "Step")) n->c = expr(p, 1);
        else {
            n->c = node(p, E_NUM, t.line);
            n->c->n = 1;
        }
        eol(p);
        n->body = block(p, depth + 1, in_sub);
        expectkw(p, "EndFor");
        eol(p);
        return n;
    }
    if (kw(p, "Sub")) {
        if (in_sub || depth) parse_error(p, t.line, t.col, "Sub is only allowed at program level");
        n = node(p, S_SUB, t.line);
        n->s = ident(p);
        if (parser_accept(p, '(')) expect(p, ')', "')'");
        eol(p);
        n->body = block(p, 0, 1);
        expectkw(p, "EndSub");
        eol(p);
        return n;
    }
    if (kw(p, "Goto")) {
        n = node(p, S_GOTO, t.line);
        n->s = ident(p);
        eol(p);
        return n;
    }
    if (t.kind == T_ID && p->t[p->pos + 1].kind == ':') {
        p->pos += 2;
        n = node(p, S_LABEL, t.line);
        n->s = t.s;
        eol(p);
        return n;
    }
    if (t.kind != T_ID) parse_error(p, t.line, t.col, "Expected a statement");
    Node * a = primary(p);
    if (parser_accept(p, '=')) {
        if (a->kind != E_VAR && a->kind != E_INDEX && a->kind != E_PROP) parse_error(p, t.line, t.col, "Invalid assignment target");
        n = node(p, S_ASSIGN, t.line);
        n->a = a;
        n->b = expr(p, 1);
    } else {
        if (a->kind != E_CALL) parse_error(p, t.line, t.col, "Expected assignment or operation call");
        n = node(p, S_EXPR, t.line);
        n->a = a;
    }
    eol(p);
    return n;
}

static Node * block(Parser * p, int depth, int in_sub) {
    if (depth > 256) parse_error(p, tok(p)->line, 1, "Block nesting limit (256)");
    Node * head = NULL, * * tail = & head;
    while (parser_accept(p, T_NL)) {
    }
    while (tok(p)->kind != T_EOF && !iskw(p, "Else") && !iskw(p, "ElseIf") && !iskw(p, "EndIf") && !iskw(p, "EndWhile") && !iskw(p, "EndFor") && !iskw(p, "EndSub")) {
        * tail = statement(p, depth, in_sub);
        tail = & (* tail)->next;
    }
    return head;
}

static Node * find_sub(Parser * p, const char * s) {
    for (Node * n = p->root; n; n = n->next) if (n->kind == S_SUB && eq(n->s, s)) return n;
    return NULL;
}

static int allow_sub_call;
static int omitted(const char * n) {
    const char * list[] = {
        "Flickr.GetRandomPicture", "Flickr.GetPictureOfMoment"
    };
    for (size_t i = 0; i < LEN(list); i++) if (eq(list[i], n)) return 1;
    return 0;
}

static void api_warning(const char * name, int line) {
    if (omitted(name)) fprintf(stderr, "warning:%d: %s: recognized but unavailable on this platform\n", line, name);
}

static void validate_expr(Parser * p, Node * n) {
    if (!n) return;
    if (n->kind == E_CALL) {
        api_warning(n->s, n->line);
        if (strchr(n->s, '.')) {
            const API * a = lookup(methods, LEN(methods), n->s);
            if (!a) parse_error(p, n->line, 1, "Unknown operation %s", n->s);
            int count = 0;
            for (Node * v = n->a; v; v = v->next) count++;
            if (count != a->args) parse_error(p, n->line, 1, "%s expects %d arguments, got %d", a->name, a->args, count);
        } else {
            if (!allow_sub_call) parse_error(p, n->line, 1, "Sub calls are statements and do not return a value");
            if (!find_sub(p, n->s)) parse_error(p, n->line, 1, "Unknown Sub %s", n->s);
            if (n->a) parse_error(p, n->line, 1, "Sub does not accept arguments");
        }
    }
    if (n->kind == E_PROP) {
        api_warning(n->s, n->line);
        const API * a = lookup(properties, LEN(properties), n->s);
        if (!a) parse_error(p, n->line, 1, "Unknown property %s", n->s);
        if (a->args == 2) parse_error(p, n->line, 1, "Event %s cannot be read", n->s);
    }
    int previous_allow = allow_sub_call;
    allow_sub_call = 0;
    for (Node * a = n->a; a; a = a->next) {
        validate_expr(p, a);
    }
    allow_sub_call = previous_allow;
    validate_expr(p, n->b);
    validate_expr(p, n->c);
}

static void collect_labels(Parser * p, Node * n, Node * * labels, int * nl) {
    for (; n; n = n->next) {
        if (n->kind == S_SUB) continue;
        if (n->kind == S_LABEL) {
            for (int i = 0; i < * nl; i++) if (eq(labels[i]->s, n->s)) parse_error(p, n->line, 1, "Duplicate label %s", n->s);
            if (* nl >= 4096) parse_error(p, n->line, 1, "Too many labels");
            labels[(* nl)++] = n;
        }
        collect_labels(p, n->body, labels, nl);
        collect_labels(p, n->other, labels, nl);
    }
}

static int node_sequence;
static void validate_block(Parser * p, Node * n, Node * * labels, int nl) {
    for (; n; n = n->next) {
        n->id =++ node_sequence;
        if (n->kind == S_SUB) continue;
        if (n->kind == S_GOTO) {
            int found = 0;
            for (int i = 0; i < nl; i++) if (eq(labels[i]->s, n->s)) found = 1;
            if (!found) parse_error(p, n->line, 1, "Unknown label in this Sub/program: %s", n->s);
        }
        if (n->kind == S_ASSIGN && n->a->kind == E_PROP) {
            api_warning(n->a->s, n->line);
            const API * a = lookup(properties, LEN(properties), n->a->s);
            if (!a) parse_error(p, n->line, 1, "Unknown property %s", n->a->s);
            if (!a->args) parse_error(p, n->line, 1, "Read-only property %s", n->a->s);
            if (a->args == 2) {
                if (n->b->kind != E_VAR || !find_sub(p, n->b->s)) parse_error(p, n->line, 1, "Event needs a declared Sub name");
            } else validate_expr(p, n->b);
        } else {
            if (n->kind == S_ASSIGN) {
                Node * base = n->a;
                while (base->kind == E_INDEX) base = base->a;
                if (base->kind != E_VAR) parse_error(p, n->line, 1, "Array assignment requires a variable");
            }
            allow_sub_call = n->kind == S_EXPR;
            validate_expr(p, n->a);
            allow_sub_call = 0;
            validate_expr(p, n->b);
            validate_expr(p, n->c);
        }
        validate_block(p, n->body, labels, nl);
        validate_block(p, n->other, labels, nl);
    }
}

static int parse_source(Parser * p, const char * s) {
    memset(p, 0, sizeof(* p));
    p->source = s;
    if (setjmp(p->bail)) return 0;
    /* Source files are UTF-8. Keep diagnostic columns as byte offsets to
     * preserve the original command-line contract. */
    int source_line = 1, source_column = 1;
    for (const char *at = s; *at;) {
        const char *next = at;
        unsigned value = slim_decode_utf8(&next);
        if ((unsigned char)*at >= 0x80 && next - at == 1)
            parse_error(p, source_line, source_column, "Invalid UTF-8 sequence");
        if (value == '\n') { source_line++; source_column = 1; }
        else source_column += (int)(next - at);
        at = next;
    }
    lex(p, s);
    p->root = block(p, 0, 0);
    if (tok(p)->kind != T_EOF) parse_error(p, tok(p)->line, tok(p)->col, "Unexpected block terminator %s", tok(p)->s);
    int subid = 0;
    for (Node * n = p->root; n; n = n->next) if (n->kind == S_SUB) {
        if (find_sub(p, n->s) != n) parse_error(p, n->line, 1, "Duplicate Sub %s", n->s);
        n->id =++ subid;
    }
    node_sequence = subid;
    Node * labels[4096];
    int nl = 0;
    collect_labels(p, p->root, labels, & nl);
    validate_block(p, p->root, labels, nl);
    for (Node * n = p->root; n; n = n->next) if (n->kind == S_SUB) {
        nl = 0;
        collect_labels(p, n->body, labels, & nl);
        validate_block(p, n->body, labels, nl);
    }
    return 1;
}

static void parser_free(Parser * p) {
    free(p->t);
    Pool * a = p->pool;
    while (a) {
        Pool * b = a->next;
        free(a->p);
        free(a);
        a = b;
    }
    memset(p, 0, sizeof(* p));
}

static void cquote(FILE * f, const char * s) {
    fputc('"', f);
    for (; * s; s++) {
        unsigned char c = (unsigned char) * s;
        if (c == '"' || c == '\\') {
            fputc('\\', f);
            fputc(c, f);
        } else if (c < 32 || c >= 127) fprintf(f, "\\%03o", c);
        else fputc(c, f);
    }
    fputc('"', f);
}

static int tempid;
static int emit_expr(FILE * f, Parser * p, Node * n) {
    int a = 0, b = 0;
    if (n->kind == E_BINARY || n->kind == E_INDEX) {
        a = emit_expr(f, p, n->a);
        b = emit_expr(f, p, n->b);
    }
    if (n->kind == E_UNARY) a = emit_expr(f, p, n->a);
    if (n->kind == E_CALL) {
        int ids[64], argc = 0;
        for (Node * v = n->a; v; v = v->next) {
            if (argc >= 64) fatal("Too many arguments");
            ids[argc++] = emit_expr(f, p, v);
        }
        int id =++ tempid;
        if (eq(n->s, "Array.RemoveValue") && n->a->kind==E_VAR) {
            if (n->a->kind != E_VAR) fatal("Array.RemoveValue requires an array variable");
            fprintf(f, "V v%d=remove_array_value(v%d.a ? ", id, ids[0]);
            cquote(f, n->a->s);
            fprintf(f, " : textof(v%d),v%d);\n", ids[0], ids[1]);
        } else if (!strchr(n->s, '.')) {
            Node * sub = find_sub(p, n->s);
            fprintf(f, "sb_sub_%d(); V v%d=(V){0};\n", sub->id, id);
        } else {
            fprintf(f, "V v%d=builtin(", id);
            cquote(f, n->s);
            fprintf(f, ",%d,(V[]){", argc);
            if (!argc) fputs("{0}", f);
            for (int i = 0; i < argc; i++) fprintf(f, "%sv%d", i ? "," : "", ids[i]);
            fputs("});\n", f);
        }
        return id;
    }
    int id =++ tempid;
    fprintf(f, "V v%d=", id);
    switch (n->kind) {
        case E_NUM : fprintf(f, "number(%.17g)", n->n);
        break;
        case E_STR : fputs("string(", f);
        cquote(f, n->s);
        fputc(')', f);
        break;
        case E_VAR : fputs("getvar(", f);
        cquote(f, n->s);
        fputc(')', f);
        break;
        case E_PROP : fputs("property_get(", f);
        cquote(f, n->s);
        fputc(')', f);
        break;
        case E_INDEX : fprintf(f, "indexval(v%d,v%d)", a, b);
        break;
        case E_BINARY : fputs("binary(", f);
        cquote(f, n->s);
        fprintf(f, ",v%d,v%d)", a, b);
        break;
        case E_UNARY : fputs("unary(", f);
        cquote(f, n->s);
        fprintf(f, ",v%d)", a);
        break;
        default: fputs("(V){0}", f);
        break;
    }
    fputs(";\n", f);
    return id;
}

static void emit_ref(FILE * f, Node * n, int * ids, int count) {
    while (n->kind == E_INDEX) n = n->a;
    fputs("refvar(", f);
    cquote(f, n->s);
    fputc(',', f);
    if (count) {
        fputs("(V[]){", f);
        for (int i = 0; i < count; i++) fprintf(f, "%sv%d", i ? "," : "", ids[i]);
        fputc('}', f);
    } else fputs("NULL", f);
    fprintf(f, ",%d)", count);
}

static int emit_keys(FILE * f, Parser * p, Node * n, int * ids, int count) {
    if (n->kind != E_INDEX) return count;
    count = emit_keys(f, p, n->a, ids, count);
    if (count >= 64) fatal("Array dimension limit (64)");
    ids[count++] = emit_expr(f, p, n->b);
    return count;
}

static void label_name(FILE * f, const char * s) {
    fputs("sb_label_", f);
    while (* s) fprintf(f, "%08x", lowerpoint(codepoint(& s)));
}

static void emit_block(FILE * f, Parser * p, Node * n) {
    for (; n; n = n->next) {
        if (n->kind == S_SUB) continue;
        if (n->kind == S_LABEL) {
            label_name(f, n->s);
            fputs(":;\n", f);
            continue;
        }
        if (n->kind == S_WHILE) {
            fprintf(f, "sb_test_%d:;\n", n->id);
        }
        if (n->kind != S_FOR) fprintf(f, "tick(%d);\n", n->line);
        switch (n->kind) {
            case S_ASSIGN : {
                fputs("{\n", f);
                Node * lhs = n->a;
                if (lhs->kind == E_PROP) {
                    const API * pr = lookup(properties, LEN(properties), lhs->s);
                    if (pr->args == 2) {
                        int ev = eq(lhs->s, "GraphicsWindow.MouseDown") ? 0 : eq(lhs->s, "GraphicsWindow.MouseMove") ? 1 : eq(lhs->s, "GraphicsWindow.KeyDown") ? 2 : eq(lhs->s, "GraphicsWindow.KeyUp") ? 3 : eq(lhs->s, "GraphicsWindow.MouseUp") ? 5 : eq(lhs->s, "Controls.ButtonClicked") ? 6 : eq(lhs->s, "Controls.TextTyped") ? 7 : eq(lhs->s,"GraphicsWindow.TextInput") ? 8 : 4;
                        fprintf(f, "event_set(%d,sb_sub_%d);\n", ev, find_sub(p, n->b->s)->id);
                    } else {
                        int v = emit_expr(f, p, n->b);
                        fputs("property_set(", f);
                        cquote(f, lhs->s);
                        fprintf(f, ",v%d);\n", v);
                    }
                } else {
                    int ids[64], count = emit_keys(f, p, lhs, ids, 0);
                    int v = emit_expr(f, p, n->b);
                    fputs("assign(", f);
                    emit_ref(f, lhs, ids, count);
                    fprintf(f, ",v%d);\n", v);
                }
                fputs("}\n", f);
                break;
            }
            case S_EXPR : {
                fputs("{\n", f);
                int v = emit_expr(f, p, n->a);
                fprintf(f, "(void)v%d;\n}\n", v);
                break;
            }
            case S_GOTO : fputs("goto ", f);
            label_name(f, n->s);
            fputs(";\n", f);
            break;
            case S_IF : {
                fputs("{\n", f);
                int v = emit_expr(f, p, n->a);
                fprintf(f, "if(!truth(v%d))goto sb_else_%d;\n}\n", v, n->id);
                emit_block(f, p, n->body);
                fprintf(f, "goto sb_end_%d;\nsb_else_%d:;\n", n->id, n->id);
                emit_block(f, p, n->other);
                fprintf(f, "sb_end_%d:;\n", n->id);
                break;
            }
            case S_WHILE : {
                fputs("{\n", f);
                int v = emit_expr(f, p, n->a);
                fprintf(f, "if(!truth(v%d))goto sb_end_%d;\n}\n", v, n->id);
                emit_block(f, p, n->body);
                fprintf(f, "goto sb_test_%d;\nsb_end_%d:;\n", n->id, n->id);
                break;
            }
            case S_FOR : {
                fprintf(f, "tick(%d);\n{\n", n->line);
                int start = emit_expr(f, p, n->a), end = emit_expr(f, p, n->b), step = emit_expr(f, p, n->c);
                fprintf(f, "sb_bound_%d=num(v%d);sb_step_%d=num(v%d);\nif(!sb_step_%d)fatal(\"Runtime line %d: For Step must not be zero\");\nassign(refvar(", n->id, end, n->id, step, n->id, n->line);
                cquote(f, n->s);
                fprintf(f, ",NULL,0),v%d);\n}\nsb_test_%d:;\ntick(%d);\n{double value=num(getvar(", start, n->id, n->line);
                cquote(f, n->s);
                fprintf(f, "));if(sb_step_%d>0?value>sb_bound_%d:value<sb_bound_%d)goto sb_end_%d;}\n", n->id, n->id, n->id, n->id);
                emit_block(f, p, n->body);
                fputs("assign(refvar(", f);
                cquote(f, n->s);
                fputs(",NULL,0),number(num(getvar(", f);
                cquote(f, n->s);
                fprintf(f, "))+sb_step_%d));\ngoto sb_test_%d;\nsb_end_%d:;\n", n->id, n->id, n->id);
                break;
            }
            default: break;
        }
    }
}

static void emit_for_decls(FILE * f, Node * n) {
    for (; n; n = n->next) {
        if (n->kind == S_SUB) continue;
        if (n->kind == S_FOR) fprintf(f, "double sb_bound_%d=0,sb_step_%d=0;\n", n->id, n->id);
        emit_for_decls(f, n->body);
        emit_for_decls(f, n->other);
    }
}

static int needs_graphics(Parser * p);
static int generate(FILE * f, Parser * p, int standalone) {
    fputs("/* Generated by Slim Basic. Author: Tóth Dániel <tothd@ujs.sk>. */\n"
    "#define _POSIX_C_SOURCE 200809L\n"
    "#define _XOPEN_SOURCE 700\n"
    "#include <stdio.h>\n"
    "#include <stdlib.h>\n"
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "#include <string.h>\n"
    "#include <wchar.h>\n"
    "#include <ctype.h>\n"
    "#include <stdarg.h>\n"
    "#include <math.h>\n"
    "#include <time.h>\n"
    "#include <errno.h>\n"
    "#include <limits.h>\n"
    "#include <signal.h>\n"
    "#include <setjmp.h>\n"
    "#ifdef _WIN32\n"
    "#define WIN32_LEAN_AND_MEAN\n"
    "#include <windows.h>\n"
    "#include <commdlg.h>\n"
    "#include <io.h>\n"
    "#include <direct.h>\n"
    "#include <process.h>\n"
    "#include <fcntl.h>\n"
    "#include <sys/stat.h>\n"
    "#ifndef PATH_MAX\n"
    "#define PATH_MAX 32768\n"
    "#endif\n"
    "#define strncasecmp _strnicmp\n"
    "#define STDIN_FILENO 0\n"
    "#define STDOUT_FILENO 1\n"
    "#define W_OK 2\n"
    "#define X_OK 0\n"
    "#define F_OK 0\n"
    "#define isatty _isatty\n"
    "#define getpid _getpid\n"
    "#define getcwd slim_getcwd\n"
    "#define read _read\n"
    "#define write _write\n"
    "#define close _close\n"
    "#define fdopen _fdopen\n"
    "#define fileno _fileno\n"
    "#define rmdir _rmdir\n"
    "#ifndef S_ISDIR\n"
    "#define S_ISDIR(m) (((m)&_S_IFMT)==_S_IFDIR)\n"
    "#endif\n"
    "#else\n"
    "#include <strings.h>\n"
    "#include <unistd.h>\n"
    "#include <fcntl.h>\n"
    "#include <sys/types.h>\n"
    "#include <sys/wait.h>\n"
    "#include <sys/stat.h>\n"
    "#include <sys/select.h>\n"
    "#include <dlfcn.h>\n"
    "#include <dirent.h>\n"
    "#include <termios.h>\n"
    "#endif\n"
    "\n", f);
    fputs(slim_platform_source, f);
    fputs(slim_unicode_source, f);
    fputs(slim_unicode_text_source, f);
    fputs(slim_media_source, f);
    fputc('\n', f);
    if (!standalone) fputs(slim_runtime_source, f);
    else {
        const char * begin = strstr(slim_runtime_source, "static int sdl_load(void)"), * end = strstr(begin, "typedef struct Str");
        fwrite(slim_runtime_source, 1,(size_t)(begin - slim_runtime_source), f);
        if (needs_graphics(p)) fputs("static int sdl_load(void){ if(sd.lib)return 1;\n"
        "extern __typeof__(*sd.Init) SDL_Init;sd.Init=SDL_Init;\n"
        "extern __typeof__(*sd.Quit) SDL_Quit;sd.Quit=SDL_Quit;\n"
        "extern __typeof__(*sd.GetError) SDL_GetError;sd.GetError=SDL_GetError;\n"
        "extern __typeof__(*sd.CreateWindow) SDL_CreateWindow;sd.CreateWindow=SDL_CreateWindow;\n"
        "extern __typeof__(*sd.DestroyWindow) SDL_DestroyWindow;sd.DestroyWindow=SDL_DestroyWindow;\n"
        "extern __typeof__(*sd.SetWindowTitle) SDL_SetWindowTitle;sd.SetWindowTitle=SDL_SetWindowTitle;\n"
        "extern __typeof__(*sd.GetGlobalMouseState) SDL_GetGlobalMouseState;sd.GetGlobalMouseState=SDL_GetGlobalMouseState;\n"
        "extern __typeof__(*sd.GetWindowPosition) SDL_GetWindowPosition;sd.GetWindowPosition=SDL_GetWindowPosition;\n"
        "extern __typeof__(*sd.SetWindowPosition) SDL_SetWindowPosition;sd.SetWindowPosition=SDL_SetWindowPosition;\n"
        "extern __typeof__(*sd.WarpMouseGlobal) SDL_WarpMouseGlobal;sd.WarpMouseGlobal=SDL_WarpMouseGlobal;\n"
        "extern __typeof__(*sd.ShowCursor) SDL_ShowCursor;sd.ShowCursor=SDL_ShowCursor;\n"
        "extern __typeof__(*sd.HideWindow) SDL_HideWindow;sd.HideWindow=SDL_HideWindow;\n"
        "extern __typeof__(*sd.SetWindowResizable) SDL_SetWindowResizable;sd.SetWindowResizable=SDL_SetWindowResizable;\n"
        "extern __typeof__(*sd.SetWindowSize) SDL_SetWindowSize;sd.SetWindowSize=SDL_SetWindowSize;\n"
        "extern __typeof__(*sd.GetWindowSize) SDL_GetWindowSize;sd.GetWindowSize=SDL_GetWindowSize;\n"
        "extern __typeof__(*sd.GetWindowID) SDL_GetWindowID;sd.GetWindowID=SDL_GetWindowID;\n"
        "extern __typeof__(*sd.ShowWindow) SDL_ShowWindow;sd.ShowWindow=SDL_ShowWindow;\n"
        "extern __typeof__(*sd.CreateRenderer) SDL_CreateRenderer;sd.CreateRenderer=SDL_CreateRenderer;\n"
        "extern __typeof__(*sd.DestroyRenderer) SDL_DestroyRenderer;sd.DestroyRenderer=SDL_DestroyRenderer;\n"
        "extern __typeof__(*sd.SetRenderDrawColor) SDL_SetRenderDrawColor;sd.SetRenderDrawColor=SDL_SetRenderDrawColor;\n"
        "extern __typeof__(*sd.RenderClear) SDL_RenderClear;sd.RenderClear=SDL_RenderClear;\n"
        "extern __typeof__(*sd.RenderFillRect) SDL_RenderFillRect;sd.RenderFillRect=SDL_RenderFillRect;\n"
        "extern __typeof__(*sd.RenderDrawRect) SDL_RenderDrawRect;sd.RenderDrawRect=SDL_RenderDrawRect;\n"
        "extern __typeof__(*sd.RenderDrawLine) SDL_RenderDrawLine;sd.RenderDrawLine=SDL_RenderDrawLine;\n"
        "extern __typeof__(*sd.RenderDrawPoint) SDL_RenderDrawPoint;sd.RenderDrawPoint=SDL_RenderDrawPoint;\n"
        "extern __typeof__(*sd.RenderPresent) SDL_RenderPresent;sd.RenderPresent=SDL_RenderPresent;\n"
        "extern __typeof__(*sd.RenderSetClipRect) SDL_RenderSetClipRect;sd.RenderSetClipRect=SDL_RenderSetClipRect;\n"
        "extern __typeof__(*sd.CreateTexture) SDL_CreateTexture;sd.CreateTexture=SDL_CreateTexture;\n"
        "extern __typeof__(*sd.DestroyTexture) SDL_DestroyTexture;sd.DestroyTexture=SDL_DestroyTexture;\n"
        "extern __typeof__(*sd.UpdateTexture) SDL_UpdateTexture;sd.UpdateTexture=SDL_UpdateTexture;\n"
        "extern __typeof__(*sd.RenderCopy) SDL_RenderCopy;sd.RenderCopy=SDL_RenderCopy;\n"
        "extern __typeof__(*sd.RenderReadPixels) SDL_RenderReadPixels;sd.RenderReadPixels=SDL_RenderReadPixels;\n"
        "extern __typeof__(*sd.PollEvent) SDL_PollEvent;sd.PollEvent=SDL_PollEvent;\n"
        "extern __typeof__(*sd.PushEvent) SDL_PushEvent;sd.PushEvent=SDL_PushEvent;\n"
        "extern __typeof__(*sd.Delay) SDL_Delay;sd.Delay=SDL_Delay;\n"
        "extern __typeof__(*sd.GetTicks) SDL_GetTicks;sd.GetTicks=SDL_GetTicks;\n"
        "extern __typeof__(*sd.ShowSimpleMessageBox) SDL_ShowSimpleMessageBox;sd.ShowSimpleMessageBox=SDL_ShowSimpleMessageBox;\n"
        "extern __typeof__(*sd.StartTextInput) SDL_StartTextInput;sd.StartTextInput=SDL_StartTextInput;\n"
        "extern __typeof__(*sd.StopTextInput) SDL_StopTextInput;sd.StopTextInput=SDL_StopTextInput;\n"
        "extern __typeof__(*sd.GetClipboardText) SDL_GetClipboardText;sd.GetClipboardText=SDL_GetClipboardText;\n"
        "extern __typeof__(*sd.SetClipboardText) SDL_SetClipboardText;sd.SetClipboardText=SDL_SetClipboardText;\n"
        "extern __typeof__(*sd.Free) SDL_free;sd.Free=SDL_free;\n"
        "extern __typeof__(*sd.GetKeyName) SDL_GetKeyName;sd.GetKeyName=SDL_GetKeyName;\n"
        "sd.lib=(void*)1;return 1;}\n", f);
        else fputs("static int sdl_load(void){return 0;}\n", f);
        fputs(end, f);
    }
    fputc('\n', f);
    for (Node * n = p->root; n; n = n->next) if (n->kind == S_SUB) fprintf(f, "static void sb_sub_%d(void);\n", n->id);
    tempid = 0;
    for (Node * n = p->root; n; n = n->next) if (n->kind == S_SUB) {
        fprintf(f, "static void sb_sub_%d(void){\nif(++sub_depth>1024)fatal(\"Sub recursion limit (1024)\");\n", n->id);
        emit_for_decls(f, n->body);
        emit_block(f, p, n->body);
        fputs("--sub_depth;\n}\n", f);
    }
    if (standalone && needs_graphics(p)) {
        fputs("static void slim_bind_media(void){\n", f);
        fputs("extern __typeof__(*slim_media_sdl.InitSubSystem) SDL_InitSubSystem;slim_media_sdl.InitSubSystem=SDL_InitSubSystem;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.QuitSubSystem) SDL_QuitSubSystem;slim_media_sdl.QuitSubSystem=SDL_QuitSubSystem;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.GetDesktopDisplayMode) SDL_GetDesktopDisplayMode;slim_media_sdl.GetDesktopDisplayMode=SDL_GetDesktopDisplayMode;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.RWFromConstMem) SDL_RWFromConstMem;slim_media_sdl.RWFromConstMem=SDL_RWFromConstMem;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.LoadWAV_RW) SDL_LoadWAV_RW;slim_media_sdl.LoadWAV_RW=SDL_LoadWAV_RW;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.FreeWAV) SDL_FreeWAV;slim_media_sdl.FreeWAV=SDL_FreeWAV;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.OpenAudioDevice) SDL_OpenAudioDevice;slim_media_sdl.OpenAudioDevice=SDL_OpenAudioDevice;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.CloseAudioDevice) SDL_CloseAudioDevice;slim_media_sdl.CloseAudioDevice=SDL_CloseAudioDevice;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.PauseAudioDevice) SDL_PauseAudioDevice;slim_media_sdl.PauseAudioDevice=SDL_PauseAudioDevice;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.LockAudioDevice) SDL_LockAudioDevice;slim_media_sdl.LockAudioDevice=SDL_LockAudioDevice;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.UnlockAudioDevice) SDL_UnlockAudioDevice;slim_media_sdl.UnlockAudioDevice=SDL_UnlockAudioDevice;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.NewAudioStream) SDL_NewAudioStream;slim_media_sdl.NewAudioStream=SDL_NewAudioStream;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.AudioStreamPut) SDL_AudioStreamPut;slim_media_sdl.AudioStreamPut=SDL_AudioStreamPut;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.AudioStreamFlush) SDL_AudioStreamFlush;slim_media_sdl.AudioStreamFlush=SDL_AudioStreamFlush;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.AudioStreamAvailable) SDL_AudioStreamAvailable;slim_media_sdl.AudioStreamAvailable=SDL_AudioStreamAvailable;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.AudioStreamGet) SDL_AudioStreamGet;slim_media_sdl.AudioStreamGet=SDL_AudioStreamGet;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.FreeAudioStream) SDL_FreeAudioStream;slim_media_sdl.FreeAudioStream=SDL_FreeAudioStream;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.ConvertSurfaceFormat) SDL_ConvertSurfaceFormat;slim_media_sdl.ConvertSurfaceFormat=SDL_ConvertSurfaceFormat;\n", f);
        fputs("extern __typeof__(*slim_media_sdl.FreeSurface) SDL_FreeSurface;slim_media_sdl.FreeSurface=SDL_FreeSurface;\n", f);
        fputs("slim_media_sdl.library=(void*)1;}\n", f);
    }
    fputs("int main(int argc,char **argv){", f);
#ifdef _WIN32
    fputs("unicode_main_args(&argc,&argv);",f);
#endif
    fputs("program_argc=argc;program_argv=argv;",f);
    if (standalone && needs_graphics(p)) fputs("slim_bind_media();", f);
    fputs("runtime_init();atexit(runtime_cleanup);\n", f);
    emit_for_decls(f, p->root);
    emit_block(f, p, p->root);
    fputs("tick(rt_line);runtime_finish();return 0;}\n", f);
    return !ferror(f);
}

static char * readfile(const char * path) {
    FILE * f = slim_fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END)) {
        fclose(f);
        return NULL;
    }
    long len = ftell(f);
    if (len < 0 || len > 16 * 1024 * 1024) {
        fclose(f);
        errno = EFBIG;
        return NULL;
    }
    rewind(f);
    char * s = mem((size_t) len + 1);
    size_t n = fread(s, 1,(size_t) len, f);
    if (n != (size_t) len || ferror(f) || memchr(s, 0, n)) {
        free(s);
        fclose(f);
        return NULL;
    }
    fclose(f);
    return s;
}
