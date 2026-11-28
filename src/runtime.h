/* Both the IDE and generated native programs use this exact runtime.
 * Stringification embeds its C source in the compiler at build time.
 * Keep preprocessor directives outside SLIM_RUNTIME. */
#define SLIM_RUNTIME(...) __VA_ARGS__ static const char slim_runtime_source[] = #__VA_ARGS__;
SLIM_RUNTIME(
typedef uint32_t U32;
typedef struct SDL_Window SW;
typedef struct SDL_Renderer SR;
typedef struct SDL_Texture ST;
typedef struct {
    int x, y, w, h;
} Rect;
typedef struct {
    int scancode, sym;
    uint16_t mod;
    U32 unused;
} Keysym;
typedef union {
    U32 type;
    struct {
        U32 type, timestamp, windowID;
        uint8_t event, p1, p2, p3;
        int data1, data2;
    } window;
    struct {
        U32 type, timestamp, windowID;
        uint8_t state, repeat, p2, p3;
        Keysym keysym;
    } key;
    struct {
        U32 type, timestamp, windowID;
        char text[32];
    } text;
    struct {
        U32 type, timestamp, windowID, which, state;
        int x, y, xrel, yrel;
    } motion;
    struct {
        U32 type, timestamp, windowID, which;
        uint8_t button, state, clicks, pad;
        int x, y;
    } button;
    struct {
        U32 type, timestamp, windowID, which;
        int x, y;
        U32 direction;
        float preciseX, preciseY;
        int mouseX, mouseY;
    } wheel;
    uint64_t align;
    uint8_t padding[56];
} Event;
typedef struct {
    void * lib;
    int(* Init)(U32);
    void(* Quit)(void);
    const char * (* GetError)(void);
    SW * (* CreateWindow)(const char *, int, int, int, int, U32);
    void(* DestroyWindow)(SW *);
    void(* SetWindowTitle)(SW *, const char *);
    U32(* GetGlobalMouseState)(int *, int *);
    void(* GetWindowPosition)(SW *, int *, int *);
    void(* SetWindowPosition)(SW *, int, int);
    int(* ShowCursor)(int);
    int(* WarpMouseGlobal)(int,int);
    void(* HideWindow)(SW *);
    void(* SetWindowResizable)(SW *, int);
    void(* SetWindowSize)(SW *, int, int);
    void(* GetWindowSize)(SW *, int *, int *);
    U32(* GetWindowID)(SW *);
    void(* ShowWindow)(SW *);
    SR * (* CreateRenderer)(SW *, int, U32);
    void(* DestroyRenderer)(SR *);
    int(* SetRenderDrawColor)(SR *, uint8_t, uint8_t, uint8_t, uint8_t);
    int(* RenderClear)(SR *);
    int(* RenderFillRect)(SR *, const Rect *);
    int(* RenderDrawRect)(SR *, const Rect *);
    int(* RenderDrawLine)(SR *, int, int, int, int);
    int(* RenderDrawPoint)(SR *, int, int);
    void(* RenderPresent)(SR *);
    int(* RenderSetClipRect)(SR *, const Rect *);
    ST * (* CreateTexture)(SR *, U32, int, int, int);
    void(* DestroyTexture)(ST *);
    int(* UpdateTexture)(ST *, const Rect *, const void *, int);
    int(* RenderCopy)(SR *, ST *, const Rect *, const Rect *);
    int(* RenderReadPixels)(SR *, const Rect *, U32, void *, int);
    int(* GetModState)(void);
    U32(* GetMouseState)(int *, int *);
    int(* PollEvent)(Event *);
    int(* PushEvent)(Event *);
    void(* Delay)(U32);
    U32(* GetTicks)(void);
    int(* ShowSimpleMessageBox)(U32, const char *, const char *, SW *);
    void(* StartTextInput)(void);
    void(* StopTextInput)(void);
    char * (* GetClipboardText)(void);
    int(* SetClipboardText)(const char *);
    void(* Free)(void *);
    const char * (* GetKeyName)(int);
} SDLAPI;
static SDLAPI sd;
static void * mem(size_t n) {
    void * p = calloc(1, n ? n : 1);
    if (!p) {
        fputs("Out of memory\n", stderr);
        exit(1);
    }
    return p;
}

static char * dupstr(const char * s) {
    size_t n = strlen(s) + 1;
    char * p = mem(n);
    memcpy(p, s, n);
    return p;
}

static void fatal(const char * fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vfprintf(stderr, fmt, a);
    va_end(a);
    fputc('\n', stderr);
    exit(1);
}

static unsigned codepoint(const char * * text) {
    return slim_decode_utf8(text);
}

static unsigned lowerpoint(unsigned c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if ((c >= 0xc0 && c <= 0xd6) || (c >= 0xd8 && c <= 0xde)) return c + 32;
    if (c >= 0x100 && c <= 0x137 && !(c & 1)) return c + 1;
    if (c >= 0x139 && c <= 0x148 && (c & 1)) return c + 1;
    if (c >= 0x14a && c <= 0x177 && !(c & 1)) return c + 1;
    if (c == 0x178) return 0xff;
    if (c >= 0x391 && c <= 0x3ab && c != 0x3a2) return c + 32;
    if (c >= 0x410 && c <= 0x42f) return c + 32;
    return slim_unicode_lower(c);
}

static int casecompare(const char * a, const char * b) {
    while (* a && * b) {
        unsigned x = lowerpoint(codepoint(& a)), y = lowerpoint(codepoint(& b));
        if (x != y) return x < y ? - 1 : 1;
    }
    return (* a != 0) - (* b != 0);
}

static int eq(const char * a, const char * b) {
    return casecompare(a, b) == 0;
}

static int sdl_load(void) {
    if (sd.lib) return 1;
    const char * names[] = { "libSDL2-2.0.so.0", "libSDL2.so", "libSDL2.dylib", "SDL2.dll", NULL };
    for (int i = 0; names[i] && !sd.lib; i++) sd.lib = slim_dlopen(names[i], 0);
    if (!sd.lib) return 0;
    struct {
        const char * name;
        void * target;
        size_t size;
    } syms[] = {
        { "SDL_Init", & sd.Init, sizeof(sd.Init) },
        { "SDL_Quit", & sd.Quit, sizeof(sd.Quit) },
        { "SDL_GetError", & sd.GetError, sizeof(sd.GetError) },
        { "SDL_CreateWindow", & sd.CreateWindow, sizeof(sd.CreateWindow) },
        { "SDL_DestroyWindow", & sd.DestroyWindow, sizeof(sd.DestroyWindow) },
        { "SDL_SetWindowTitle", & sd.SetWindowTitle, sizeof(sd.SetWindowTitle) },
        { "SDL_GetGlobalMouseState", & sd.GetGlobalMouseState, sizeof(sd.GetGlobalMouseState) },
        { "SDL_GetWindowPosition", & sd.GetWindowPosition, sizeof(sd.GetWindowPosition) },
        { "SDL_SetWindowPosition", & sd.SetWindowPosition, sizeof(sd.SetWindowPosition) },
        { "SDL_WarpMouseGlobal", & sd.WarpMouseGlobal, sizeof(sd.WarpMouseGlobal) },
        { "SDL_ShowCursor", & sd.ShowCursor, sizeof(sd.ShowCursor) },
        { "SDL_HideWindow", & sd.HideWindow, sizeof(sd.HideWindow) },
        { "SDL_SetWindowResizable", & sd.SetWindowResizable, sizeof(sd.SetWindowResizable) },
        { "SDL_SetWindowSize", & sd.SetWindowSize, sizeof(sd.SetWindowSize) },
        { "SDL_GetWindowSize", & sd.GetWindowSize, sizeof(sd.GetWindowSize) },
        { "SDL_GetWindowID", & sd.GetWindowID, sizeof(sd.GetWindowID) },
        { "SDL_ShowWindow", & sd.ShowWindow, sizeof(sd.ShowWindow) },
        { "SDL_CreateRenderer", & sd.CreateRenderer, sizeof(sd.CreateRenderer) },
        { "SDL_DestroyRenderer", & sd.DestroyRenderer, sizeof(sd.DestroyRenderer) },
        { "SDL_SetRenderDrawColor", & sd.SetRenderDrawColor, sizeof(sd.SetRenderDrawColor) },
        { "SDL_RenderClear", & sd.RenderClear, sizeof(sd.RenderClear) },
        { "SDL_RenderFillRect", & sd.RenderFillRect, sizeof(sd.RenderFillRect) },
        { "SDL_RenderDrawRect", & sd.RenderDrawRect, sizeof(sd.RenderDrawRect) },
        { "SDL_RenderDrawLine", & sd.RenderDrawLine, sizeof(sd.RenderDrawLine) },
        { "SDL_RenderDrawPoint", & sd.RenderDrawPoint, sizeof(sd.RenderDrawPoint) },
        { "SDL_RenderPresent", & sd.RenderPresent, sizeof(sd.RenderPresent) },
        { "SDL_RenderSetClipRect", & sd.RenderSetClipRect, sizeof(sd.RenderSetClipRect) },
        { "SDL_CreateTexture", & sd.CreateTexture, sizeof(sd.CreateTexture) },
        { "SDL_DestroyTexture", & sd.DestroyTexture, sizeof(sd.DestroyTexture) },
        { "SDL_UpdateTexture", & sd.UpdateTexture, sizeof(sd.UpdateTexture) },
        { "SDL_RenderCopy", & sd.RenderCopy, sizeof(sd.RenderCopy) },
        { "SDL_RenderReadPixels", & sd.RenderReadPixels, sizeof(sd.RenderReadPixels) },
        { "SDL_GetModState", & sd.GetModState, sizeof(sd.GetModState) },
        { "SDL_GetMouseState", & sd.GetMouseState, sizeof(sd.GetMouseState) },
        { "SDL_PollEvent", & sd.PollEvent, sizeof(sd.PollEvent) },
        { "SDL_PushEvent", & sd.PushEvent, sizeof(sd.PushEvent) },
        { "SDL_Delay", & sd.Delay, sizeof(sd.Delay) },
        { "SDL_GetTicks", & sd.GetTicks, sizeof(sd.GetTicks) },
        { "SDL_ShowSimpleMessageBox", & sd.ShowSimpleMessageBox, sizeof(sd.ShowSimpleMessageBox) },
        { "SDL_StartTextInput", & sd.StartTextInput, sizeof(sd.StartTextInput) },
        { "SDL_StopTextInput", & sd.StopTextInput, sizeof(sd.StopTextInput) },
        { "SDL_GetClipboardText", & sd.GetClipboardText, sizeof(sd.GetClipboardText) },
        { "SDL_SetClipboardText", & sd.SetClipboardText, sizeof(sd.SetClipboardText) },
        { "SDL_free", & sd.Free, sizeof(sd.Free) },
        { "SDL_GetKeyName", & sd.GetKeyName, sizeof(sd.GetKeyName) }
    };
    for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); i++) {
        void * p = slim_dlsym(sd.lib, syms[i].name);
        if (!p) fatal("Missing SDL2 symbol: %s", syms[i].name);
        if (syms[i].size != sizeof(p)) fatal("Unsupported function-pointer ABI");
        memcpy(syms[i].target, & p, sizeof(p));
    }
    return 1;
}

typedef struct Str {
    size_t refs;
    char text[];
} Str;
typedef struct Arr Arr;
typedef struct {
    double n;
    Str * s;
    Arr * a;
    int kind;
} V;
typedef struct Entry {
    char * key;
    V value;
    struct Entry * next;
} Entry;
struct Arr {
    size_t refs;
    Entry * bucket[127];
};
static V * temps;
static size_t ntemp, ctemp, temp_floor;
static Arr * globals, * stacks;
static int rt_line = 1, rt_done, callback_depth, sub_depth;
static void(* event_handlers[9])(void);
static unsigned hashkey(const char * s) {
    unsigned h = 2166136261u;
    while (* s) h = (h ^ lowerpoint(codepoint(& s))) * 16777619u;
    return h % 127;
}

static void retain(V v) {
    if (v.s) v.s->refs++;
    if (v.a) v.a->refs++;
}

static void release(V v);
static void arr_free(Arr * a) {
    for (int i = 0; i < 127; i++) {
        Entry * e = a->bucket[i];
        while (e) {
            Entry * n = e->next;
            free(e->key);
            release(e->value);
            free(e);
            e = n;
        }
    }
    free(a);
}

static void release(V v) {
    if (v.s && !-- v.s->refs) free(v.s);
    if (v.a && !-- v.a->refs) arr_free(v.a);
}

static V track(V v) {
    if (v.s || v.a) {
        if (ntemp == ctemp) {
            ctemp = ctemp ? ctemp * 2 : 256;
            void * p = realloc(temps, ctemp * sizeof(V));
            if (!p) fatal("Out of memory");
            temps = p;
        }
        temps[ntemp++] = v;
    }
    return v;
}

static V hold(V v) {
    retain(v);
    return track(v);
}

static void clear_temp(void) {
    while (ntemp > temp_floor) release(temps[-- ntemp]);
}

static V number(double n) {
    V v = { 0 };
    v.n = n;
    v.kind = 1;
    return v;
}

static V string(const char * s) {
    V v = { 0 };
    size_t n = strlen(s);
    v.s = mem(sizeof(Str) + n + 1);
    v.s->refs = 1;
    memcpy(v.s->text, s, n + 1);
    v.kind = 2;
    return track(v);
}

static const char * textof(V v) {
    if (v.s) return v.s->text;
    if (v.kind == 1) {
        char b[64];
        snprintf(b, sizeof(b), "%.15g", v.n == 0 ? 0 : v.n);
        return string(b).s->text;
    }
    return "";
}

static int numeric(V v, double * n) {
    if (v.kind == 1) {
        * n = v.n;
        return 1;
    }
    const char * s = textof(v);
    if (!* s) {
        * n = 0;
        return 1;
    }
    char * end;
    errno = 0;
    double x = strtod(s, & end);
    if (end == s) return 0;
    while (isspace((unsigned char) * end)) end++;
    if (end == s || * end || errno || !isfinite(x)) return 0;
    * n = x;
    return 1;
}

static double num(V v) {
    double n = 0;
    numeric(v, & n);
    return n;
}

static int truth(V v) {
    if (v.kind == 1) return v.n != 0;
    return eq(textof(v), "true");
}

static V boolean(int b) {
    return string(b ? "True" : "False");
}

static void assign(V * p, V v) {
    retain(v);
    release(* p);
    * p = v;
}

static Arr * array_new(void) {
    Arr * a = mem(sizeof(Arr));
    a->refs = 1;
    return a;
}

static Entry * entry(Arr * a, const char * key, int create) {
    unsigned h = hashkey(key);
    for (Entry * e = a->bucket[h]; e; e = e->next) if (eq(e->key, key)) return e;
    if (!create) return NULL;
    Entry * e = mem(sizeof(Entry));
    e->key = dupstr(key);
    e->next = a->bucket[h];
    a->bucket[h] = e;
    return e;
}

static Arr * array_copy(Arr * a) {
    Arr * b = array_new();
    for (int i = 0; i < 127; i++) for (Entry * e = a->bucket[i]; e; e = e->next) assign(& entry(b, e->key, 1)->value, e->value);
    return b;
}

static V getvar(const char * name) {
    if (!globals) globals = array_new();
    Entry * e = entry(globals, name, 0);
    return e ? hold(e->value) : eq(name, "true") ? string("True") : eq(name, "false") ? string("False") :(V) { 0 };
}

static V indexval(V v, V key) {
    if (!v.a) return (V) { 0 };
    Entry * e = entry(v.a, textof(key), 0);
    return e ? hold(e->value) :(V) { 0 };
}

static V * refvar(const char * name, V * keys, int count) {
    if (!globals) globals = array_new();
    V * p = & entry(globals, name, 1)->value;
    for (int i = 0; i < count; i++) {
        if (!p->a) {
            release(* p);
            * p = (V) { 0 };
            p->a = array_new();
            p->kind = 3;
        } else if (p->a->refs > 1) {
            Arr * a = array_copy(p->a);
            release(* p);
            p->a = a;
        }
        p = & entry(p->a, textof(keys[i]), 1)->value;
    }
    return p;
}

static V unary(const char * op, V a) {
    return eq(op, "not") ? boolean(!truth(a)) : number(eq(op, "-") ? - num(a) : num(a));
}

static V binary(const char * op, V a, V b) {
    double x, y;
    int an = numeric(a, & x), bn = numeric(b, & y);
    if (eq(op, "+")) {
        if (an && bn) return number(x + y);
        const char * as = textof(a), * bs = textof(b);
        size_t n = strlen(as), m = strlen(bs);
        char * s = mem(n + m + 1);
        memcpy(s, as, n);
        memcpy(s + n, bs, m + 1);
        V v = string(s);
        free(s);
        return v;
    }
    if (eq(op, "-")) return number(num(a) - num(b));
    if (eq(op, "*")) return number(num(a) * num(b));
    if (eq(op, "/")) {
        y = num(b);
        if (y == 0) fatal("Runtime line %d: division by zero", rt_line);
        return number(num(a) / y);
    }
    if (eq(op, "and")) return boolean(truth(a) && truth(b));
    if (eq(op, "or")) return boolean(truth(a) || truth(b));
    int boolean_text = (eq(textof(a), "true") || eq(textof(a), "false")) &&
                       (eq(textof(b), "true") || eq(textof(b), "false"));
    int c = boolean_text ? casecompare(textof(a), textof(b)) : an && bn ? (x > y) - (x < y) : strcmp(textof(a), textof(b));
    if (eq(op, "=")) return boolean(c == 0);
    if (eq(op, "<>")) return boolean(c != 0);
    if (eq(op, "<")) return boolean(c < 0);
    if (eq(op, ">")) return boolean(c > 0);
    if (eq(op, "<=")) return boolean(c <= 0);
    if (eq(op, ">=")) return boolean(c >= 0);
    fatal("Runtime line %d: unknown operator %s", rt_line, op);
    return (V) { 0 };
}

static const unsigned font_points[] = {
    32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 223, 224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239, 240, 241, 242, 243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255, 336, 337, 368, 369, 8592, 8594, 256, 257, 258, 259, 260, 261, 262, 263, 264, 265, 266, 267, 268, 269, 270, 271, 272, 273, 274, 275, 276, 277, 278, 279, 280, 281, 282, 283, 284, 285, 286, 287, 288, 289, 290, 291, 292, 293, 294, 295, 296, 297, 298, 299, 300, 301, 302, 303, 304, 305, 306, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 319, 320, 321, 322, 323, 324, 325, 326, 327, 328, 329, 330, 331, 332, 333, 334, 335, 338, 339, 340, 341, 342, 343, 344, 345, 346, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356, 357, 358, 359, 360, 361, 362, 363, 364, 365, 366, 367, 370, 371, 372, 373, 374, 375, 376, 377, 378, 379, 380, 381, 382, 383
};
static const unsigned char glyphs[][16] = {
    {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 16, 16, 16, 16, 16, 16, 0, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 0, 40, 40, 40, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 18, 18, 22, 127, 36, 36, 254, 40, 72, 72, 0, 0, 0, 0
    },
    {
        0, 0, 0, 8, 62, 73, 72, 56, 14, 9, 73, 62, 8, 8, 0, 0
    },
    {
        0, 0, 0, 96, 144, 144, 98, 28, 102, 9, 9, 6, 0, 0, 0, 0
    },
    {
        0, 0, 0, 28, 32, 32, 48, 73, 77, 69, 98, 61, 0, 0, 0, 0
    },
    {
        0, 0, 0, 16, 16, 16, 16, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 12, 8, 8, 16, 16, 16, 16, 16, 16, 8, 8, 4, 0, 0, 0
    },
    {
        0, 48, 16, 16, 8, 8, 8, 8, 8, 8, 16, 16, 32, 0, 0, 0
    },
    {
        0, 0, 0, 8, 73, 62, 28, 107, 8, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 16, 16, 16, 254, 16, 16, 16, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 24, 24, 16, 32, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 0, 56, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 24, 24, 0, 0, 0, 0
    },
    {
        0, 0, 0, 2, 4, 4, 8, 8, 24, 16, 16, 32, 32, 64, 0, 0
    },
    {
        0, 0, 0, 28, 34, 65, 65, 73, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        0, 0, 0, 56, 8, 8, 8, 8, 8, 8, 8, 62, 0, 0, 0, 0
    },
    {
        0, 0, 0, 62, 67, 1, 1, 2, 12, 24, 32, 127, 0, 0, 0, 0
    },
    {
        0, 0, 0, 62, 65, 1, 3, 28, 3, 1, 67, 62, 0, 0, 0, 0
    },
    {
        0, 0, 0, 6, 10, 26, 18, 34, 66, 127, 2, 2, 0, 0, 0, 0
    },
    {
        0, 0, 0, 126, 64, 64, 124, 3, 1, 1, 67, 60, 0, 0, 0, 0
    },
    {
        0, 0, 0, 30, 33, 64, 94, 99, 65, 65, 35, 30, 0, 0, 0, 0
    },
    {
        0, 0, 0, 127, 2, 2, 4, 4, 8, 24, 16, 32, 0, 0, 0, 0
    },
    {
        0, 0, 0, 62, 65, 65, 65, 62, 99, 65, 97, 62, 0, 0, 0, 0
    },
    {
        0, 0, 0, 60, 98, 65, 65, 99, 61, 1, 66, 60, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 24, 24, 0, 0, 0, 24, 24, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 24, 24, 0, 0, 0, 24, 24, 16, 32, 0, 0
    },
    {
        0, 0, 0, 0, 0, 1, 14, 112, 112, 14, 1, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 127, 0, 0, 127, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 64, 56, 7, 7, 56, 64, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 56, 68, 4, 8, 16, 16, 0, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 0, 30, 51, 33, 71, 73, 73, 73, 71, 32, 48, 30, 0, 0
    },
    {
        0, 0, 0, 8, 20, 20, 20, 34, 34, 62, 99, 65, 0, 0, 0, 0
    },
    {
        0, 0, 0, 126, 65, 65, 65, 126, 65, 65, 65, 126, 0, 0, 0, 0
    },
    {
        0, 0, 0, 30, 33, 64, 64, 64, 64, 64, 33, 30, 0, 0, 0, 0
    },
    {
        0, 0, 0, 124, 66, 65, 65, 65, 65, 65, 66, 124, 0, 0, 0, 0
    },
    {
        0, 0, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 0, 0, 127, 64, 64, 64, 127, 64, 64, 64, 64, 0, 0, 0, 0
    },
    {
        0, 0, 0, 30, 33, 64, 64, 67, 65, 65, 33, 30, 0, 0, 0, 0
    },
    {
        0, 0, 0, 65, 65, 65, 65, 127, 65, 65, 65, 65, 0, 0, 0, 0
    },
    {
        0, 0, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 0, 28, 4, 4, 4, 4, 4, 4, 68, 56, 0, 0, 0, 0
    },
    {
        0, 0, 0, 66, 68, 72, 80, 112, 72, 68, 68, 66, 0, 0, 0, 0
    },
    {
        0, 0, 0, 64, 64, 64, 64, 64, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 0, 0, 99, 99, 85, 85, 85, 73, 65, 65, 65, 0, 0, 0, 0
    },
    {
        0, 0, 0, 97, 97, 81, 81, 73, 69, 69, 67, 67, 0, 0, 0, 0
    },
    {
        0, 0, 0, 28, 34, 65, 65, 65, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        0, 0, 0, 126, 67, 65, 65, 67, 126, 64, 64, 64, 0, 0, 0, 0
    },
    {
        0, 0, 0, 28, 34, 65, 65, 65, 65, 65, 35, 30, 6, 2, 0, 0
    },
    {
        0, 0, 0, 126, 67, 65, 65, 126, 66, 65, 65, 64, 0, 0, 0, 0
    },
    {
        0, 0, 0, 62, 97, 64, 96, 62, 3, 1, 67, 62, 0, 0, 0, 0
    },
    {
        0, 0, 0, 254, 16, 16, 16, 16, 16, 16, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        0, 0, 0, 65, 99, 34, 34, 34, 20, 20, 20, 8, 0, 0, 0, 0
    },
    {
        0, 0, 0, 129, 129, 129, 90, 90, 90, 102, 102, 102, 0, 0, 0, 0
    },
    {
        0, 0, 0, 99, 34, 20, 28, 8, 20, 54, 34, 65, 0, 0, 0, 0
    },
    {
        0, 0, 0, 130, 68, 40, 40, 16, 16, 16, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 0, 127, 3, 6, 4, 8, 16, 48, 96, 127, 0, 0, 0, 0
    },
    {
        0, 28, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 28, 0, 0, 0
    },
    {
        0, 0, 0, 64, 32, 32, 16, 16, 24, 8, 8, 4, 4, 2, 0, 0
    },
    {
        0, 56, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 56, 0, 0, 0
    },
    {
        0, 0, 0, 16, 40, 68, 198, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0
    },
    {
        0, 0, 16, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 28, 34, 2, 62, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 64, 64, 64, 64, 124, 102, 66, 66, 66, 102, 124, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 28, 34, 64, 64, 64, 34, 28, 0, 0, 0, 0
    },
    {
        0, 2, 2, 2, 2, 62, 102, 66, 66, 66, 102, 62, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 60, 102, 66, 126, 64, 98, 60, 0, 0, 0, 0
    },
    {
        0, 12, 16, 16, 16, 124, 16, 16, 16, 16, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 62, 102, 66, 66, 66, 102, 58, 2, 34, 28, 0
    },
    {
        0, 64, 64, 64, 64, 92, 98, 66, 66, 66, 66, 66, 0, 0, 0, 0
    },
    {
        0, 16, 0, 0, 0, 112, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 8, 0, 0, 0, 56, 8, 8, 8, 8, 8, 8, 8, 8, 112, 0
    },
    {
        0, 64, 64, 64, 64, 68, 72, 80, 112, 72, 68, 66, 0, 0, 0, 0
    },
    {
        0, 112, 16, 16, 16, 16, 16, 16, 16, 16, 16, 14, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 127, 73, 73, 73, 73, 73, 73, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 92, 98, 66, 66, 66, 66, 66, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 124, 102, 66, 66, 66, 102, 124, 64, 64, 64, 0
    },
    {
        0, 0, 0, 0, 0, 62, 102, 66, 66, 66, 102, 58, 2, 2, 2, 0
    },
    {
        0, 0, 0, 0, 0, 60, 50, 32, 32, 32, 32, 32, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 60, 66, 64, 60, 2, 66, 60, 0, 0, 0, 0
    },
    {
        0, 0, 0, 16, 16, 126, 16, 16, 16, 16, 16, 14, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 66, 102, 36, 36, 60, 24, 24, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 129, 129, 90, 90, 90, 36, 36, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 102, 36, 24, 24, 24, 36, 102, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 66, 34, 36, 36, 20, 24, 8, 8, 16, 48, 0
    },
    {
        0, 0, 0, 0, 0, 126, 2, 4, 24, 32, 64, 126, 0, 0, 0, 0
    },
    {
        0, 28, 16, 16, 16, 16, 96, 16, 16, 16, 16, 16, 12, 0, 0, 0
    },
    {
        0, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 0, 0
    },
    {
        0, 112, 16, 16, 16, 16, 12, 16, 16, 16, 16, 16, 96, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 57, 70, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 127, 65, 65, 65, 65, 65, 65, 65, 65, 65, 127, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 16, 16, 0, 16, 16, 16, 16, 16, 16, 0, 0
    },
    {
        0, 0, 0, 16, 16, 56, 84, 80, 80, 80, 84, 56, 16, 16, 0, 0
    },
    {
        0, 0, 0, 28, 32, 32, 32, 120, 32, 32, 32, 252, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 66, 60, 36, 36, 60, 66, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 130, 68, 40, 238, 16, 254, 16, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 0, 16, 16, 16, 16, 16, 0, 0, 16, 16, 16, 16, 16, 0
    },
    {
        0, 0, 0, 60, 64, 96, 88, 76, 100, 52, 12, 4, 120, 0, 0, 0
    },
    {
        0, 0, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 60, 66, 157, 161, 161, 157, 66, 60, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 60, 2, 30, 34, 62, 0, 62, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 18, 54, 108, 108, 54, 18, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 127, 1, 1, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 0, 56, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 60, 66, 189, 165, 185, 173, 66, 60, 0, 0, 0, 0, 0
    },
    {
        0, 0, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 24, 36, 36, 24, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 16, 16, 254, 16, 16, 0, 254, 0, 0, 0, 0
    },
    {
        0, 0, 0, 60, 4, 8, 16, 60, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 60, 4, 24, 4, 60, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 8, 16, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 66, 66, 66, 66, 66, 70, 127, 64, 64, 64, 0
    },
    {
        0, 0, 0, 63, 125, 125, 125, 29, 5, 5, 5, 5, 5, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 24, 24, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 8, 56, 0
    },
    {
        0, 0, 0, 24, 8, 8, 8, 28, 0, 0, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 28, 34, 34, 34, 28, 0, 62, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 72, 108, 54, 54, 108, 72, 0, 0, 0, 0, 0
    },
    {
        0, 0, 96, 32, 32, 32, 118, 56, 192, 4, 12, 20, 30, 4, 0, 0
    },
    {
        0, 0, 96, 32, 32, 32, 118, 56, 192, 30, 2, 4, 8, 30, 0, 0
    },
    {
        0, 0, 120, 8, 48, 8, 126, 56, 192, 4, 12, 20, 30, 4, 0, 0
    },
    {
        0, 0, 0, 0, 0, 16, 16, 0, 16, 16, 48, 96, 64, 68, 56, 0
    },
    {
        16, 8, 0, 8, 20, 20, 20, 34, 34, 62, 99, 65, 0, 0, 0, 0
    },
    {
        4, 8, 0, 8, 20, 20, 20, 34, 34, 62, 99, 65, 0, 0, 0, 0
    },
    {
        8, 20, 0, 8, 20, 20, 20, 34, 34, 62, 99, 65, 0, 0, 0, 0
    },
    {
        58, 46, 0, 8, 20, 20, 20, 34, 34, 62, 99, 65, 0, 0, 0, 0
    },
    {
        0, 20, 0, 8, 20, 20, 20, 34, 34, 62, 99, 65, 0, 0, 0, 0
    },
    {
        28, 20, 20, 8, 8, 20, 20, 20, 34, 62, 34, 65, 0, 0, 0, 0
    },
    {
        0, 0, 0, 62, 40, 40, 40, 78, 72, 120, 136, 142, 0, 0, 0, 0
    },
    {
        0, 0, 0, 30, 33, 64, 64, 64, 64, 64, 33, 30, 4, 4, 28, 0
    },
    {
        32, 16, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        8, 16, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        24, 36, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 20, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        32, 16, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        8, 16, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        16, 40, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 40, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 0, 124, 66, 65, 65, 241, 65, 65, 66, 124, 0, 0, 0, 0
    },
    {
        58, 46, 0, 97, 97, 81, 81, 73, 69, 69, 67, 67, 0, 0, 0, 0
    },
    {
        16, 8, 0, 28, 34, 65, 65, 65, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        4, 8, 0, 28, 34, 65, 65, 65, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        8, 20, 0, 28, 34, 65, 65, 65, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        58, 46, 0, 28, 34, 65, 65, 65, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        0, 20, 0, 28, 34, 65, 65, 65, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 66, 36, 24, 24, 36, 66, 0, 0, 0, 0, 0
    },
    {
        0, 0, 31, 35, 67, 69, 73, 81, 97, 98, 188, 0, 0, 0, 0, 0
    },
    {
        16, 8, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        4, 8, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        8, 20, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        0, 20, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        8, 16, 0, 130, 68, 40, 40, 16, 16, 16, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 0, 64, 126, 67, 65, 67, 126, 64, 64, 64, 0, 0, 0, 0
    },
    {
        0, 56, 68, 68, 72, 80, 80, 92, 70, 66, 66, 92, 0, 0, 0, 0
    },
    {
        0, 0, 16, 8, 0, 28, 34, 2, 62, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 8, 16, 0, 28, 34, 2, 62, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 24, 36, 0, 28, 34, 2, 62, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 52, 44, 0, 28, 34, 2, 62, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 40, 0, 0, 28, 34, 2, 62, 66, 70, 58, 0, 0, 0, 0
    },
    {
        24, 36, 36, 24, 0, 28, 34, 2, 62, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 108, 18, 18, 126, 80, 80, 110, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 28, 34, 64, 64, 64, 34, 28, 4, 4, 28, 0
    },
    {
        0, 0, 16, 8, 0, 60, 102, 66, 126, 64, 98, 60, 0, 0, 0, 0
    },
    {
        0, 0, 8, 16, 0, 60, 102, 66, 126, 64, 98, 60, 0, 0, 0, 0
    },
    {
        0, 0, 24, 36, 0, 60, 102, 66, 126, 64, 98, 60, 0, 0, 0, 0
    },
    {
        0, 0, 72, 0, 0, 60, 102, 66, 126, 64, 98, 60, 0, 0, 0, 0
    },
    {
        0, 0, 16, 8, 0, 112, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 8, 16, 0, 112, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 48, 72, 0, 112, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 40, 0, 0, 112, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 48, 28, 56, 4, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        0, 0, 52, 44, 0, 92, 98, 66, 66, 66, 66, 66, 0, 0, 0, 0
    },
    {
        0, 0, 16, 8, 0, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        0, 0, 8, 16, 0, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        0, 0, 24, 36, 0, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        0, 0, 52, 44, 0, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        0, 0, 36, 0, 0, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 24, 24, 0, 255, 0, 24, 24, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 62, 102, 78, 90, 114, 102, 124, 0, 0, 0, 0, 0
    },
    {
        0, 0, 16, 8, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 8, 16, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 24, 36, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 36, 0, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 8, 16, 0, 66, 34, 36, 36, 20, 24, 8, 8, 16, 48, 0
    },
    {
        0, 64, 64, 64, 64, 124, 102, 66, 66, 66, 102, 124, 64, 64, 64, 0
    },
    {
        0, 0, 40, 0, 0, 66, 34, 36, 36, 20, 24, 8, 8, 16, 48, 0
    },
    {
        20, 40, 0, 28, 34, 65, 65, 65, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        0, 0, 20, 40, 0, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        20, 40, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        0, 0, 20, 40, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 0, 64, 254, 64, 0, 0, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 0, 4, 2, 254, 6, 0, 0, 0, 0, 0, 0
    },
    {
        62, 0, 0, 8, 20, 20, 20, 34, 34, 62, 99, 65, 0, 0, 0, 0
    },
    {
        0, 0, 60, 0, 0, 28, 34, 2, 62, 66, 70, 58, 0, 0, 0, 0
    },
    {
        28, 0, 0, 8, 20, 20, 20, 34, 34, 62, 99, 65, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 28, 34, 2, 62, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 0, 8, 20, 20, 20, 34, 34, 62, 99, 65, 2, 2, 3, 0
    },
    {
        0, 0, 0, 0, 0, 28, 34, 2, 62, 66, 70, 58, 4, 4, 6, 0
    },
    {
        4, 8, 0, 30, 33, 64, 64, 64, 64, 64, 33, 30, 0, 0, 0, 0
    },
    {
        0, 0, 4, 8, 0, 28, 34, 64, 64, 64, 34, 28, 0, 0, 0, 0
    },
    {
        12, 18, 0, 30, 33, 64, 64, 64, 64, 64, 33, 30, 0, 0, 0, 0
    },
    {
        0, 0, 12, 18, 0, 28, 34, 64, 64, 64, 34, 28, 0, 0, 0, 0
    },
    {
        16, 0, 0, 30, 33, 64, 64, 64, 64, 64, 33, 30, 0, 0, 0, 0
    },
    {
        0, 0, 16, 0, 0, 28, 34, 64, 64, 64, 34, 28, 0, 0, 0, 0
    },
    {
        18, 12, 0, 30, 33, 64, 64, 64, 64, 64, 33, 30, 0, 0, 0, 0
    },
    {
        0, 0, 18, 12, 0, 28, 34, 64, 64, 64, 34, 28, 0, 0, 0, 0
    },
    {
        36, 24, 0, 124, 66, 65, 65, 65, 65, 65, 66, 124, 0, 0, 0, 0
    },
    {
        0, 2, 2, 2, 2, 62, 102, 66, 66, 66, 102, 62, 0, 0, 0, 0
    },
    {
        0, 0, 0, 124, 66, 65, 65, 241, 65, 65, 66, 124, 0, 0, 0, 0
    },
    {
        0, 2, 2, 15, 2, 62, 102, 66, 66, 66, 102, 62, 0, 0, 0, 0
    },
    {
        60, 0, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 0, 60, 0, 0, 60, 102, 66, 126, 64, 98, 60, 0, 0, 0, 0
    },
    {
        24, 0, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 60, 102, 66, 126, 64, 98, 60, 0, 0, 0, 0
    },
    {
        16, 0, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 0, 16, 0, 0, 60, 102, 66, 126, 64, 98, 60, 0, 0, 0, 0
    },
    {
        0, 0, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 4, 4, 6, 0
    },
    {
        0, 0, 0, 0, 0, 60, 102, 66, 126, 64, 98, 60, 4, 4, 6, 0
    },
    {
        36, 24, 0, 127, 64, 64, 64, 127, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 60, 102, 66, 126, 64, 98, 60, 0, 0, 0, 0
    },
    {
        24, 36, 0, 30, 33, 64, 64, 67, 65, 65, 33, 30, 0, 0, 0, 0
    },
    {
        0, 0, 24, 36, 0, 62, 102, 66, 66, 66, 102, 58, 2, 34, 28, 0
    },
    {
        24, 0, 0, 30, 33, 64, 64, 67, 65, 65, 33, 30, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 62, 102, 66, 66, 66, 102, 58, 2, 34, 28, 0
    },
    {
        16, 0, 0, 30, 33, 64, 64, 67, 65, 65, 33, 30, 0, 0, 0, 0
    },
    {
        0, 0, 16, 0, 0, 62, 102, 66, 66, 66, 102, 58, 2, 34, 28, 0
    },
    {
        0, 0, 0, 30, 33, 64, 64, 67, 65, 65, 33, 30, 0, 12, 8, 0
    },
    {
        0, 8, 24, 0, 62, 102, 66, 66, 66, 102, 58, 2, 34, 28, 0, 0
    },
    {
        8, 20, 0, 65, 65, 65, 65, 127, 65, 65, 65, 65, 0, 0, 0, 0
    },
    {
        0, 64, 64, 64, 64, 92, 98, 66, 66, 66, 66, 66, 0, 0, 0, 0
    },
    {
        0, 0, 0, 65, 65, 255, 65, 127, 65, 65, 65, 65, 0, 0, 0, 0
    },
    {
        0, 64, 64, 240, 64, 92, 98, 66, 66, 66, 66, 66, 0, 0, 0, 0
    },
    {
        116, 92, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 52, 44, 0, 112, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        124, 0, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 60, 0, 0, 112, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        56, 0, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 112, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 16, 16, 24, 0
    },
    {
        0, 16, 0, 0, 0, 112, 16, 16, 16, 16, 16, 124, 8, 8, 12, 0
    },
    {
        16, 0, 0, 124, 16, 16, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 112, 16, 16, 16, 16, 16, 124, 0, 0, 0, 0
    },
    {
        0, 0, 0, 231, 65, 65, 65, 65, 65, 65, 73, 230, 0, 0, 0, 0
    },
    {
        0, 34, 0, 0, 0, 110, 34, 34, 34, 34, 34, 250, 2, 2, 28, 0
    },
    {
        24, 36, 0, 28, 4, 4, 4, 4, 4, 4, 68, 56, 0, 0, 0, 0
    },
    {
        0, 0, 24, 36, 0, 56, 8, 8, 8, 8, 8, 8, 8, 8, 112, 0
    },
    {
        0, 0, 0, 66, 68, 72, 80, 112, 72, 68, 68, 66, 0, 12, 8, 0
    },
    {
        0, 64, 64, 64, 64, 68, 72, 80, 112, 72, 68, 66, 0, 12, 8, 0
    },
    {
        0, 0, 0, 0, 0, 68, 72, 80, 112, 72, 68, 66, 0, 0, 0, 0
    },
    {
        32, 64, 0, 64, 64, 64, 64, 64, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 112, 16, 16, 16, 16, 16, 16, 16, 16, 16, 14, 0, 0, 0, 0
    },
    {
        0, 0, 0, 64, 64, 64, 64, 64, 64, 64, 64, 127, 0, 12, 8, 0
    },
    {
        0, 112, 16, 16, 16, 16, 16, 16, 16, 16, 16, 14, 0, 24, 16, 0
    },
    {
        0, 0, 0, 76, 72, 64, 64, 64, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 112, 19, 18, 16, 16, 16, 16, 16, 16, 16, 14, 0, 0, 0, 0
    },
    {
        0, 0, 0, 64, 64, 64, 70, 70, 64, 64, 64, 127, 0, 0, 0, 0
    },
    {
        0, 112, 16, 16, 16, 16, 19, 19, 16, 16, 16, 14, 0, 0, 0, 0
    },
    {
        0, 0, 0, 128, 128, 144, 224, 128, 128, 128, 128, 254, 0, 0, 0, 0
    },
    {
        0, 112, 16, 16, 22, 24, 48, 112, 16, 16, 16, 14, 0, 0, 0, 0
    },
    {
        8, 16, 0, 97, 97, 81, 81, 73, 69, 69, 67, 67, 0, 0, 0, 0
    },
    {
        0, 0, 8, 16, 0, 92, 98, 66, 66, 66, 66, 66, 0, 0, 0, 0
    },
    {
        0, 0, 0, 97, 97, 81, 81, 73, 69, 69, 67, 67, 0, 24, 16, 0
    },
    {
        0, 0, 0, 0, 0, 92, 98, 66, 66, 66, 66, 66, 0, 24, 16, 0
    },
    {
        36, 24, 0, 97, 97, 81, 81, 73, 69, 69, 67, 67, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 92, 98, 66, 66, 66, 66, 66, 0, 0, 0, 0
    },
    {
        0, 96, 96, 64, 128, 46, 49, 33, 33, 33, 33, 33, 0, 0, 0, 0
    },
    {
        0, 0, 0, 94, 99, 65, 65, 65, 65, 65, 65, 65, 1, 1, 6, 0
    },
    {
        0, 0, 0, 0, 0, 92, 98, 66, 66, 66, 66, 66, 2, 2, 12, 0
    },
    {
        62, 0, 0, 28, 34, 65, 65, 65, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        0, 0, 60, 0, 0, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        28, 0, 0, 28, 34, 65, 65, 65, 65, 65, 34, 28, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 60, 102, 66, 66, 66, 102, 60, 0, 0, 0, 0
    },
    {
        0, 0, 0, 63, 72, 72, 72, 79, 72, 72, 72, 63, 0, 0, 0, 0
    },
    {
        0, 0, 0, 0, 0, 44, 82, 82, 94, 80, 80, 46, 0, 0, 0, 0
    },
    {
        8, 16, 0, 126, 67, 65, 65, 126, 66, 65, 65, 64, 0, 0, 0, 0
    },
    {
        0, 0, 4, 8, 0, 60, 50, 32, 32, 32, 32, 32, 0, 0, 0, 0
    },
    {
        0, 0, 0, 126, 67, 65, 65, 126, 66, 65, 65, 64, 0, 12, 8, 0
    },
    {
        0, 0, 0, 0, 0, 60, 50, 32, 32, 32, 32, 32, 0, 48, 32, 0
    },
    {
        36, 24, 0, 126, 67, 65, 65, 126, 66, 65, 65, 64, 0, 0, 0, 0
    },
    {
        0, 0, 18, 12, 0, 60, 50, 32, 32, 32, 32, 32, 0, 0, 0, 0
    },
    {
        8, 16, 0, 62, 97, 64, 96, 62, 3, 1, 67, 62, 0, 0, 0, 0
    },
    {
        0, 0, 8, 16, 0, 60, 66, 64, 60, 2, 66, 60, 0, 0, 0, 0
    },
    {
        24, 36, 0, 62, 97, 64, 96, 62, 3, 1, 67, 62, 0, 0, 0, 0
    },
    {
        0, 0, 24, 36, 0, 60, 66, 64, 60, 2, 66, 60, 0, 0, 0, 0
    },
    {
        0, 0, 0, 62, 97, 64, 96, 62, 3, 1, 67, 62, 8, 8, 56, 0
    },
    {
        0, 0, 0, 0, 0, 60, 66, 64, 60, 2, 66, 60, 8, 8, 56, 0
    },
    {
        36, 24, 0, 62, 97, 64, 96, 62, 3, 1, 67, 62, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 60, 66, 64, 60, 2, 66, 60, 0, 0, 0, 0
    },
    {
        0, 0, 0, 254, 16, 16, 16, 16, 16, 16, 16, 16, 8, 8, 56, 0
    },
    {
        0, 0, 0, 16, 16, 126, 16, 16, 16, 16, 16, 14, 4, 4, 28, 0
    },
    {
        40, 16, 0, 254, 16, 16, 16, 16, 16, 16, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 6, 20, 16, 126, 16, 16, 16, 16, 16, 14, 0, 0, 0, 0
    },
    {
        0, 0, 0, 254, 16, 16, 16, 16, 124, 16, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 0, 16, 16, 126, 16, 56, 16, 16, 16, 14, 0, 0, 0, 0
    },
    {
        58, 46, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        0, 0, 52, 44, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        62, 0, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        0, 0, 60, 0, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        28, 0, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        36, 36, 24, 65, 65, 65, 65, 65, 65, 65, 65, 62, 0, 0, 0, 0
    },
    {
        24, 36, 36, 24, 0, 66, 66, 66, 66, 66, 70, 58, 0, 0, 0, 0
    },
    {
        0, 0, 0, 65, 65, 65, 65, 65, 65, 65, 65, 62, 16, 16, 24, 0
    },
    {
        0, 0, 0, 0, 0, 66, 66, 66, 66, 66, 70, 58, 2, 2, 3, 0
    },
    {
        24, 36, 0, 129, 129, 129, 90, 90, 90, 102, 102, 102, 0, 0, 0, 0
    },
    {
        0, 0, 24, 36, 0, 129, 129, 90, 90, 90, 36, 36, 0, 0, 0, 0
    },
    {
        16, 40, 0, 130, 68, 40, 40, 16, 16, 16, 16, 16, 0, 0, 0, 0
    },
    {
        0, 0, 24, 36, 0, 66, 34, 36, 36, 20, 24, 8, 8, 16, 48, 0
    },
    {
        0, 40, 0, 130, 68, 40, 40, 16, 16, 16, 16, 16, 0, 0, 0, 0
    },
    {
        8, 16, 0, 127, 3, 6, 4, 8, 16, 48, 96, 127, 0, 0, 0, 0
    },
    {
        0, 0, 4, 8, 0, 126, 2, 4, 24, 32, 64, 126, 0, 0, 0, 0
    },
    {
        16, 0, 0, 127, 3, 6, 4, 8, 16, 48, 96, 127, 0, 0, 0, 0
    },
    {
        0, 0, 16, 0, 0, 126, 2, 4, 24, 32, 64, 126, 0, 0, 0, 0
    },
    {
        36, 24, 0, 127, 3, 6, 4, 8, 16, 48, 96, 127, 0, 0, 0, 0
    },
    {
        0, 0, 36, 24, 0, 126, 2, 4, 24, 32, 64, 126, 0, 0, 0, 0
    },
    {
        0, 12, 16, 16, 16, 112, 16, 16, 16, 16, 16, 16, 0, 0, 0, 0
    },
};
static int font_index(unsigned cp) {
    for (size_t i = 0; i < sizeof(font_points) / sizeof(* font_points); i++) if (font_points[i] == cp) return (int) i;
    return 31;
}

typedef struct {
    const char * name;
    U32 rgb;
} NamedColor;
static const NamedColor colors[] = {
    { "aliceblue", 0xF0F8FFu },
    { "antiquewhite", 0xFAEBD7u },
    { "aqua", 0x00FFFFu },
    { "aquamarine", 0x7FFFD4u },
    { "azure", 0xF0FFFFu },
    { "beige", 0xF5F5DCu },
    { "bisque", 0xFFE4C4u },
    { "black", 0x000000u },
    { "blanchedalmond", 0xFFEBCDu },
    { "blue", 0x0000FFu },
    { "blueviolet", 0x8A2BE2u },
    { "brown", 0xA52A2Au },
    { "burlywood", 0xDEB887u },
    { "cadetblue", 0x5F9EA0u },
    { "chartreuse", 0x7FFF00u },
    { "chocolate", 0xD2691Eu },
    { "coral", 0xFF7F50u },
    { "cornflowerblue", 0x6495EDu },
    { "cornsilk", 0xFFF8DCu },
    { "crimson", 0xDC143Cu },
    { "cyan", 0x00FFFFu },
    { "darkblue", 0x00008Bu },
    { "darkcyan", 0x008B8Bu },
    { "darkgoldenrod", 0xB8860Bu },
    { "darkgray", 0xA9A9A9u },
    { "darkgreen", 0x006400u },
    { "darkgrey", 0xA9A9A9u },
    { "darkkhaki", 0xBDB76Bu },
    { "darkmagenta", 0x8B008Bu },
    { "darkolivegreen", 0x556B2Fu },
    { "darkorange", 0xFF8C00u },
    { "darkorchid", 0x9932CCu },
    { "darkred", 0x8B0000u },
    { "darksalmon", 0xE9967Au },
    { "darkseagreen", 0x8FBC8Fu },
    { "darkslateblue", 0x483D8Bu },
    { "darkslategray", 0x2F4F4Fu },
    { "darkslategrey", 0x2F4F4Fu },
    { "darkturquoise", 0x00CED1u },
    { "darkviolet", 0x9400D3u },
    { "darkyellow", 0x808000u },
    { "deeppink", 0xFF1493u },
    { "deepskyblue", 0x00BFFFu },
    { "dimgray", 0x696969u },
    { "dimgrey", 0x696969u },
    { "dodgerblue", 0x1E90FFu },
    { "firebrick", 0xB22222u },
    { "floralwhite", 0xFFFAF0u },
    { "forestgreen", 0x228B22u },
    { "fuchsia", 0xFF00FFu },
    { "gainsboro", 0xDCDCDCu },
    { "ghostwhite", 0xF8F8FFu },
    { "gold", 0xFFD700u },
    { "goldenrod", 0xDAA520u },
    { "gray", 0x808080u },
    { "green", 0x008000u },
    { "greenyellow", 0xADFF2Fu },
    { "grey", 0x808080u },
    { "honeydew", 0xF0FFF0u },
    { "hotpink", 0xFF69B4u },
    { "indianred", 0xCD5C5Cu },
    { "indigo", 0x4B0082u },
    { "ivory", 0xFFFFF0u },
    { "khaki", 0xF0E68Cu },
    { "lavender", 0xE6E6FAu },
    { "lavenderblush", 0xFFF0F5u },
    { "lawngreen", 0x7CFC00u },
    { "lemonchiffon", 0xFFFACDu },
    { "lightblue", 0xADD8E6u },
    { "lightcoral", 0xF08080u },
    { "lightcyan", 0xE0FFFFu },
    { "lightgoldenrodyellow", 0xFAFAD2u },
    { "lightgray", 0xD3D3D3u },
    { "lightgreen", 0x90EE90u },
    { "lightgrey", 0xD3D3D3u },
    { "lightpink", 0xFFB6C1u },
    { "lightsalmon", 0xFFA07Au },
    { "lightseagreen", 0x20B2AAu },
    { "lightskyblue", 0x87CEFAu },
    { "lightslategray", 0x778899u },
    { "lightslategrey", 0x778899u },
    { "lightsteelblue", 0xB0C4DEu },
    { "lightyellow", 0xFFFFE0u },
    { "lime", 0x00FF00u },
    { "limegreen", 0x32CD32u },
    { "linen", 0xFAF0E6u },
    { "magenta", 0xFF00FFu },
    { "maroon", 0x800000u },
    { "mediumaquamarine", 0x66CDAAu },
    { "mediumblue", 0x0000CDu },
    { "mediumorchid", 0xBA55D3u },
    { "mediumpurple", 0x9370DBu },
    { "mediumseagreen", 0x3CB371u },
    { "mediumslateblue", 0x7B68EEu },
    { "mediumspringgreen", 0x00FA9Au },
    { "mediumturquoise", 0x48D1CCu },
    { "mediumvioletred", 0xC71585u },
    { "midnightblue", 0x191970u },
    { "mintcream", 0xF5FFFAu },
    { "mistyrose", 0xFFE4E1u },
    { "moccasin", 0xFFE4B5u },
    { "navajowhite", 0xFFDEADu },
    { "navy", 0x000080u },
    { "oldlace", 0xFDF5E6u },
    { "olive", 0x808000u },
    { "olivedrab", 0x6B8E23u },
    { "orange", 0xFFA500u },
    { "orangered", 0xFF4500u },
    { "orchid", 0xDA70D6u },
    { "palegoldenrod", 0xEEE8AAu },
    { "palegreen", 0x98FB98u },
    { "paleturquoise", 0xAFEEEEu },
    { "palevioletred", 0xDB7093u },
    { "papayawhip", 0xFFEFD5u },
    { "peachpuff", 0xFFDAB9u },
    { "peru", 0xCD853Fu },
    { "pink", 0xFFC0CBu },
    { "plum", 0xDDA0DDu },
    { "powderblue", 0xB0E0E6u },
    { "purple", 0x800080u },
    { "rebeccapurple", 0x663399u },
    { "red", 0xFF0000u },
    { "rosybrown", 0xBC8F8Fu },
    { "royalblue", 0x4169E1u },
    { "saddlebrown", 0x8B4513u },
    { "salmon", 0xFA8072u },
    { "sandybrown", 0xF4A460u },
    { "seagreen", 0x2E8B57u },
    { "seashell", 0xFFF5EEu },
    { "sienna", 0xA0522Du },
    { "silver", 0xC0C0C0u },
    { "skyblue", 0x87CEEBu },
    { "slateblue", 0x6A5ACDu },
    { "slategray", 0x708090u },
    { "slategrey", 0x708090u },
    { "snow", 0xFFFAFAu },
    { "springgreen", 0x00FF7Fu },
    { "steelblue", 0x4682B4u },
    { "tan", 0xD2B48Cu },
    { "teal", 0x008080u },
    { "thistle", 0xD8BFD8u },
    { "tomato", 0xFF6347u },
    { "turquoise", 0x40E0D0u },
    { "violet", 0xEE82EEu },
    { "wheat", 0xF5DEB3u },
    { "white", 0xFFFFFFu },
    { "whitesmoke", 0xF5F5F5u },
    { "yellow", 0xFFFF00u },
    { "yellowgreen", 0x9ACD32u },
};
static U32 color(V v) {
    const char * s = textof(v);
    if (* s == '#' && strlen(s) == 7) {
        char * e;
        unsigned long c = strtoul(s + 1, & e, 16);
        if (!* e) return 0xff000000u | (U32) c;
    }
    for (size_t i = 0; i < sizeof(colors) / sizeof(colors[0]); i++) if (eq(s, colors[i].name)) return 0xff000000u | colors[i].rgb;
    fprintf(stderr, "Runtime line %d: unknown color '%s'; using black\n", rt_line, s);
    return 0xff000000u;
}

typedef struct {
    double zx, zy, x, y, w, h, fromx, fromy, tox, toy, rotation;
    U32 brush, pen;
    double penwidth;
    int ellipse, active, deleted, image, hidden, kind, text_size, text_italic;
    double points[6], scale_x, scale_y;
    int opacity;
    char *text;
    char text_font[256];
    U32 start, duration;
} Shape;
static Shape * shapes;
static int nshapes, cshapes;
static SW * gw;
static SR * gr;
static ST * gt;
static U32 * canvas, * frame;
static int gw_w = 640, gw_h = 480, dirty = 1;
static U32 background = 0xffffffffu, pen = 0xff000000u, brush = 0xff0000ffu;
static double penwidth = 1, mouse_x, mouse_y, turtle_x = 320, turtle_y = 240, turtle_angle, turtle_speed = 5;
static int graphics_hidden;
static char lasttext[64];
static int mouse_right, cursor_left, cursor_top;
static int mouse_left, turtle_visible, turtle_pen = 1, graphics_closed;
static char gw_title[512] = "Slim Basic - GraphicsWindow", lastkey[128] = "", fg_name[64] = "Gray";
static int timer_interval = 100, timer_paused;
static double timer_due;
static char font_name[256] = "Monospace";
static int font_size = 16, font_italic, font_bold, win_left = 100, win_top = 100, can_resize = 1;
static struct timespec epoch;
static U32 last_frame, last_poll;
static int dispatching, console_colored;
typedef struct {
    int kind, hidden, deleted, size, italic;
    double x, y, w, h;
    U32 color;
    char *text;
    char font[256];
    size_t caret;
    int select_all, multiline;
} Control;
static Control *controls;
static int ncontrols, ccontrols, control_focus = -1, control_pressed = -1;
static int last_button = -1, last_textbox = -1;
static void pump(void);
static void raster_text(double, double, double, const char *);
static void controls_render(void);
static void controls_event(const Event *);
static void shape_extra(U32 *, const Shape *);
static V control_id(int i) {
    char id[40];
    if (i < 0) return string("");
    snprintf(id, sizeof(id), "Control%d", i+1);
    return string(id);
}
static int control_index(V value) {
    const char *id = textof(value);
    if (strncasecmp(id, "Control", 7)) return -1;
    char *end; long i = strtol(id+7, &end, 10);
    return *end || i < 1 || i > ncontrols || controls[i-1].deleted ? -1 : (int)i-1;
}

static int clampi(double v, int lo, int hi) {
    if (!isfinite(v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return (int) v;
}

static void graphics_buffers(int w, int h) {
    w = clampi(w, 1, 4096);
    h = clampi(h, 1, 4096);
    U32 * p = mem((size_t) w * h * 4), * f = mem((size_t) w * h * 4);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) p[y * w + x] = (canvas && x < gw_w && y < gw_h) ? canvas[y * gw_w + x] : background;
    free(canvas);
    free(frame);
    canvas = p;
    frame = f;
    gw_w = w;
    gw_h = h;
    if (gt) sd.DestroyTexture(gt);
    gt = sd.CreateTexture(gr, 0x16362004u, 1, w, h);
    if (!gt) fatal("SDL texture: %s", sd.GetError());
    dirty = 1;
}

static void graphics(void) {
    if (gw) return;
    if (graphics_closed) return;
    if (!sdl_load()) fatal("Graphics require SDL2. Linux: libsdl2-2.0-0; Windows: SDL2.dll.");
    if (sd.Init(0x20u) != 0) fatal("SDL2: %s", sd.GetError());
    turtle_x = gw_w / 2.;
    turtle_y = gw_h / 2.;
    gw = sd.CreateWindow(gw_title, win_left, win_top, gw_w, gw_h,(can_resize ? 0x20u : 0) | (graphics_hidden ? 0x8u : 0x4u));
    if (!gw) fatal("SDL2 window: %s", sd.GetError());
    gr = sd.CreateRenderer(gw, - 1, 1);
    if (!gr) fatal("SDL2 renderer: %s", sd.GetError());
    graphics_buffers(gw_w, gw_h);
    last_poll = sd.GetTicks();
}

static void pixel(U32 * p, int x, int y, U32 c) {
    if (x >= 0 && y >= 0 && x < gw_w && y < gw_h) p[y * gw_w + x] = c;
}

static void raster_rect(U32 * p, double xx, double yy, double ww, double hh, U32 c, int fill, double thick) {
    double x2 = xx + ww, y2 = yy + hh;
    if (xx > x2) {
        double t = xx;
        xx = x2;
        x2 = t;
    }
    if (yy > y2) {
        double t = yy;
        yy = y2;
        y2 = t;
    }
    int x0 = clampi(floor(xx), 0, gw_w), y0 = clampi(floor(yy), 0, gw_h), xr = clampi(ceil(x2), 0, gw_w), yb = clampi(ceil(y2), 0, gw_h);
    for (int y = y0; y < yb; y++) for (int x = x0; x < xr; x++) if (fill || x < xx + thick || x >= x2 - thick || y < yy + thick || y >= y2 - thick) pixel(p, x, y, c);
}

static void raster_ellipse(U32 * p, double x, double y, double w, double h, U32 c, int fill, double thick) {
    if (w <= 0 || h <= 0) return;
    double rx = w / 2, ry = h / 2, cx = x + rx, cy = y + ry, ix = fmax(0, rx - thick), iy = fmax(0, ry - thick);
    int l = clampi(floor(x), 0, gw_w), r = clampi(ceil(x + w), 0, gw_w), t = clampi(floor(y), 0, gw_h), b = clampi(ceil(y + h), 0, gw_h);
    for (int yy = t; yy < b; yy++) for (int xx = l; xx < r; xx++) {
        double dx = xx + .5 - cx, dy = yy + .5 - cy;
        if (dx * dx / (rx * rx) + dy * dy / (ry * ry) <= 1 && (fill || ix == 0 || iy == 0 || dx * dx / (ix * ix) + dy * dy / (iy * iy) >= 1)) pixel(p, xx, yy, c);
    }
}

static int linecode(double x, double y) {
    return (x < 0 ? 1 : 0) | (x > gw_w - 1 ? 2 : 0) | (y < 0 ? 4 : 0) | (y > gw_h - 1 ? 8 : 0);
}

static void raster_line(U32 * p, double x, double y, double xx, double yy, U32 c, double width) {
    if (!isfinite(x) || !isfinite(y) || !isfinite(xx) || !isfinite(yy)) return;
    for (int k = 0; k < 12; k++) {
        int a = linecode(x, y), b = linecode(xx, yy);
        if (!(a | b)) break;
        if (a & b) return;
        int v = a ? a : b;
        double u = 0, w = 0;
        if (v & 8) {
            w = gw_h - 1;
            u = x + (xx - x) * (w - y) / (yy - y);
        } else if (v & 4) {
            w = 0;
            u = x + (xx - x) * (- y) / (yy - y);
        } else if (v & 2) {
            u = gw_w - 1;
            w = y + (yy - y) * (u - x) / (xx - x);
        } else {
            u = 0;
            w = y + (yy - y) * (- x) / (xx - x);
        }
        if (a) {
            x = u;
            y = w;
        } else {
            xx = u;
            yy = w;
        }
    }
    int x0 = (int) lround(x), y0 = (int) lround(y), x1 = (int) lround(xx), y1 = (int) lround(yy), dx = abs(x1 - x0), sx = x0 < x1 ? 1 : - 1, dy = - abs(y1 - y0), sy = y0 < y1 ? 1 : - 1, err = dx + dy;
    int pw = clampi(width, 1, 100);
    for (;;) {
        if (pw == 1) pixel(p, x0, y0, c);
        else raster_ellipse(p, x0 - pw / 2., y0 - pw / 2., pw, pw, c, 1, 1);
        if (x0 == x1 && y0 == y1) break;
        int e = 2 * err;
        if (e >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static int update_shapes(void) {
    int active = 0;
    U32 now = sd.GetTicks();
    for (int i = 0; i < nshapes; i++) if (shapes[i].active) {
        Shape * s = & shapes[i];
        double f = s->duration ? (double)(U32)(now - s->start) / s->duration : 1;
        if (f >= 1) {
            f = 1;
            s->active = 0;
        } else active = 1;
        s->x = s->fromx + (s->tox - s->fromx) * f;
        s->y = s->fromy + (s->toy - s->fromy) * f;
        dirty = 1;
    }
    return active;
}

/* Inverse-map only the rotated bounding box; the unrotated path keeps the
 * original primitive rasterization and pixel coverage. */
static void raster_rotated_shape(U32 *pixels, const Shape *shape) {
    double width = shape->w, height = shape->h;
    if (width <= 0 || height <= 0 || !isfinite(width) || !isfinite(height) || !isfinite(shape->x) || !isfinite(shape->y)) return;
    double angle = shape->rotation * 0.017453292519943295;
    double cosine = cos(angle), sine = sin(angle), cx = shape->x+width/2, cy = shape->y+height/2;
    double hw = (fabs(cosine)*width + fabs(sine)*height)/2;
    double hh = (fabs(sine)*width + fabs(cosine)*height)/2;
    int left = slim_clip_coordinate(floor(cx-hw), gw_w), right = slim_clip_coordinate(ceil(cx+hw), gw_w);
    int top = slim_clip_coordinate(floor(cy-hh), gw_h), bottom = slim_clip_coordinate(ceil(cy+hh), gw_h);
    for (int y = top; y < bottom; y++) for (int x = left; x < right; x++) {
        double dx = x+0.5-cx, dy = y+0.5-cy;
        double u = cosine*dx+sine*dy+width/2, v = -sine*dx+cosine*dy+height/2;
        if (u < 0 || v < 0 || u >= width || v >= height) continue;
        int inside = 1, outline = 0;
        if (shape->ellipse) {
            double a = (u-width/2)/(width/2), b = (v-height/2)/(height/2);
            inside = a*a+b*b <= 1;
            double ix = width/2-shape->penwidth, iy = height/2-shape->penwidth;
            outline = ix <= 0 || iy <= 0 || (u-width/2)*(u-width/2)/(ix*ix)+(v-height/2)*(v-height/2)/(iy*iy) >= 1;
        } else outline = u < shape->penwidth || v < shape->penwidth || u >= width-shape->penwidth || v >= height-shape->penwidth;
        if (inside) pixels[y*gw_w+x] = outline ? shape->pen : shape->brush;
    }
}

static void present(void) {
    if (!gw) return;
    update_shapes();
    U32 now = sd.GetTicks();
    if (!dirty || (U32)(now - last_frame) < 16) return;
    last_frame = now;
    memcpy(frame, canvas,(size_t) gw_w * gw_h * 4);
    for (int i = 0; i < nshapes; i++) {
        Shape * s = & shapes[i];
        if (s->deleted || s->hidden || s->opacity==0) continue;
        U32 *before=NULL;if(s->opacity<100){before=mem((size_t)gw_w*gw_h*4);memcpy(before,frame,(size_t)gw_w*gw_h*4);}
        if (s->kind) { shape_extra(frame, s); }
        else if (s->image) {
            slim_image_draw(frame, gw_w, gw_h, s->image, s->x, s->y, s->w, s->h, s->rotation);
        } else if (s->rotation != 0) {
            raster_rotated_shape(frame, s);
        } else if (s->ellipse) {
            raster_ellipse(frame, s->x, s->y, s->w, s->h, s->brush, 1, 1);
            raster_ellipse(frame, s->x, s->y, s->w, s->h, s->pen, 0, s->penwidth);
        } else {
            raster_rect(frame, s->x, s->y, s->w, s->h, s->brush, 1, 1);
            raster_rect(frame, s->x, s->y, s->w, s->h, s->pen, 0, s->penwidth);
        }
        if(before){for(int pixel=0;pixel<gw_w*gw_h;pixel++){U32 a=before[pixel],b=frame[pixel];unsigned alpha=(unsigned)s->opacity;
            unsigned r=(((a>>16)&255)*(100-alpha)+((b>>16)&255)*alpha)/100;
            unsigned g=(((a>>8)&255)*(100-alpha)+((b>>8)&255)*alpha)/100;
            unsigned blue=((a&255)*(100-alpha)+(b&255)*alpha)/100;frame[pixel]=0xff000000u|(r<<16)|(g<<8)|blue;}free(before);}
    }
    controls_render();
    if (turtle_visible) {
        double a = turtle_angle * 0.017453292519943295, dx = sin(a), dy = - cos(a);
        raster_ellipse(frame, turtle_x - 7, turtle_y - 7, 14, 14, 0xff32a852u, 1, 1);
        raster_line(frame, turtle_x, turtle_y, turtle_x + dx * 13, turtle_y + dy * 13, 0xff103d20u, 3);
    }
    sd.UpdateTexture(gt, NULL, frame, gw_w * 4);
    sd.SetRenderDrawColor(gr, 240, 240, 240, 255);
    sd.RenderClear(gr);
    sd.RenderCopy(gr, gt, NULL, NULL);
    sd.RenderPresent(gr);
    dirty = 0;
}

static void invoke_event(int which) {
    if (dispatching || !event_handlers[which]) return;
    size_t floor = temp_floor;
    int line = rt_line;
    temp_floor = ntemp;
    dispatching = 1;
    callback_depth++;
    event_handlers[which]();
    callback_depth--;
    clear_temp();
    temp_floor = floor;
    rt_line = line;
    dispatching = 0;
}

static const char * key_name(int k) {
    switch (k) {
        case 13 : return "Return";
        case 27 : return "Escape";
        case 32 : return "Space";
        case 1073741904 : return "Left";
        case 1073741903 : return "Right";
        case 1073741906 : return "Up";
        case 1073741905 : return "Down";
        case 8 : return "Back";
        case 9 : return "Tab";
    }
    const char * s = sd.GetKeyName(k);
    return s ? s : "";
}

static double elapsed_ms(void) {
    struct timespec t;
    slim_clock(& t);
    return (t.tv_sec - epoch.tv_sec) * 1000. + (t.tv_nsec - epoch.tv_nsec) / 1e6;
}

static void timer_poll(void) {
    if (dispatching || timer_paused || !event_handlers[4]) return;
    double now = elapsed_ms();
    if (now >= timer_due) {
        timer_due = now + timer_interval;
        invoke_event(4);
        timer_due = elapsed_ms() + timer_interval;
    }
}

static void pump(void) {
    timer_poll();
    if (!gw) return;
    if (dispatching) {
        present();
        return;
    }
    Event e;
    while (sd.PollEvent(& e)) {
        if (e.type == 0x100u || (e.type == 0x200u && e.window.event == 14)) {
            rt_done = 1;
            graphics_closed = 1;
            return;
        }
        if (e.type == 0x200u && (e.window.event == 5 || e.window.event == 6)) {
            int w = e.window.data1, h = e.window.data2;
            if (w != gw_w || h != gw_h) graphics_buffers(w, h);
        }
        if (e.type == 0x400u) {
            mouse_x = e.motion.x;
            mouse_y = e.motion.y;
            mouse_left = (e.motion.state & 1) != 0;
            mouse_right = (e.motion.state & 4) != 0;
            invoke_event(1);
        }
        if (e.type == 0x401u || e.type == 0x402u) {
            mouse_x = e.button.x;
            mouse_y = e.button.y;
            if (e.button.button == 1) mouse_left = e.type == 0x401u;
            if (e.button.button == 3) mouse_right = e.type == 0x401u;
            controls_event(&e);
            invoke_event(e.type == 0x401u ? 0 : 5);
        }
        if (e.type == 0x200u && e.window.event == 13) {
            mouse_left = mouse_right = 0; control_pressed = -1;
        }
        if(e.type==0x303u){snprintf(lasttext,sizeof(lasttext),"%s",e.text.text);invoke_event(8);}
        if (e.type == 0x303u || e.type == 0x300u) controls_event(&e);
        if (e.type == 0x300u || e.type == 0x301u) {
            snprintf(lastkey, sizeof(lastkey), "%s", key_name(e.key.keysym.sym));
            invoke_event(e.type == 0x300u ? 2 : 3);
        }
    }
    present();
    last_poll = sd.GetTicks();
}

static void tick(int line) {
    rt_line = line;
    clear_temp();
    if (rt_done) exit(0);
    if (event_handlers[4] || (gw && (U32)(sd.GetTicks() - last_poll) >= 4)) pump();
    if (rt_done) exit(0);
}

static void delay_ms(double ms) {
    int n = clampi(ms, 0, 2147483000);
    struct timespec start, now;
    slim_clock(& start);
    for (;;) {
        pump();
        if (rt_done) return;
        slim_clock(& now);
        double elapsed = (now.tv_sec - start.tv_sec) * 1000. + (now.tv_nsec - start.tv_nsec) / 1e6;
        if (elapsed >= n) return;
        int part = (int) fmin(n - elapsed, 8);
        struct timespec t = { 0,(long)(part > 0 ? part : 1) * 1000000 };
        slim_sleep(& t, NULL);
    }
}

static void event_set(int which, void(* fn)(void)) {
    event_handlers[which] = fn;
    if (which == 4) {
        timer_due = elapsed_ms() + timer_interval;
        timer_paused = 0;
    } else {graphics();if(which==8)sd.StartTextInput();}
}

/* File helpers use UTF-8 paths and preserve empty files. */
static char file_error[512], console_background[64]="Black", console_title[512]="Slim Basic";
static int console_visible=1, console_left, console_top, program_argc;
static char **program_argv;
static V file_result(int ok) {snprintf(file_error,sizeof(file_error),"%s",ok?"":strerror(errno?errno:EIO));return string(ok?"SUCCESS":"FAILED");}
static char *file_read_all(const char *path,size_t *length) {
    FILE *f=slim_fopen(path,"rb");if(!f){snprintf(file_error,sizeof(file_error),"%s",strerror(errno));return NULL;}
    char *data=mem(1);size_t size=0;char chunk[8192];size_t n;int ok=1;
    while((n=fread(chunk,1,sizeof(chunk),f))) {if(size+n>32u*1024u*1024u){errno=EFBIG;ok=0;break;}char *p=realloc(data,size+n+1);if(!p)fatal("Out of memory");data=p;memcpy(data+size,chunk,n);size+=n;}
    if(ferror(f))ok=0;fclose(f);if(!ok){snprintf(file_error,sizeof(file_error),"%s",strerror(errno?errno:EIO));free(data);return NULL;}
    data[size]=0;*length=size;file_error[0]=0;return data;
}
static int file_write_all(const char *path,const char *data,size_t length,int append) {
    FILE *f=slim_fopen(path,append?"ab":"wb");if(!f)return 0;
    int ok=fwrite(data,1,length,f)==length;if(fclose(f))ok=0;return ok;
}
static int file_make_parents(const char *path) {
    char *copy=dupstr(path);size_t n=strlen(copy);int ok=1;
    for(size_t i=1;i<=n;i++)if(copy[i]=='/' || copy[i]=='\\' || !copy[i]) {char c=copy[i];copy[i]=0;
        if(*copy && copy[i-1]!=':' && slim_path_kind(copy)!=2 && slim_make_dir(copy)) {ok=0;copy[i]=c;break;}copy[i]=c;
    }free(copy);return ok;
}
static int file_delete_tree(const char *path,int depth) {
    if(depth>128){errno=ELOOP;return 0;}
    if(slim_is_link(path))return slim_remove_link(path)==0;
    int n;char **list=slim_list_dir(path,&n);if(n<0)return 0;int ok=1;
    for(int i=0;i<n;i++){size_t cap=strlen(path)+strlen(list[i])+2;char *child=mem(cap);snprintf(child,cap,"%s/%s",path,list[i]);
        if(ok)ok=slim_path_kind(child)==2?file_delete_tree(child,depth+1):slim_unlink(child)==0;
        free(child);free(list[i]);
    }free(list);return ok && slim_remove_dir(path)==0;
}
static V file_builtin(const char *name,V *a) {
    file_error[0]=0;
    if(eq(name,"File.GetTemporaryFilePath")){char path[PATH_MAX];if(!slim_temp_file(path,sizeof(path))){file_result(0);return string("");}return string(path);}
    if(eq(name,"File.GetSettingsFilePath")){const char *base=getenv("APPDATA");if(!base || !*base)base=getenv("XDG_CONFIG_HOME");if(!base || !*base)base=getenv("HOME");if(!base)base=".";
        const char *program=program_argc?program_argv[0]:"slimbasic";const char *slash=strrchr(program,'/'),*back=strrchr(program,'\\');if(back && (!slash || back>slash))slash=back;program=slash?slash+1:program;
        char path[PATH_MAX];snprintf(path,sizeof(path),"%s/%s.settings",base,program);return string(path);}
    const char *path=textof(a[0]);
    if(eq(name,"File.CreateDirectory"))return file_result(file_make_parents(path));
    if(eq(name,"File.DeleteDirectory"))return file_result(file_delete_tree(path,0));
    if(eq(name,"File.DeleteFile"))return file_result(!slim_unlink(path));
    if(eq(name,"File.GetFiles") || eq(name,"File.GetDirectories")){
        int n,count=0;char **list=slim_list_dir(path,&n);if(n<0)return file_result(0);V result={0};result.kind=3;result.a=array_new();track(result);
        for(int i=0;i<n;i++){size_t cap=strlen(path)+strlen(list[i])+2;char *full=mem(cap);snprintf(full,cap,"%s/%s",path,list[i]);
            if(slim_path_kind(full)==(eq(name,"File.GetDirectories")?2:1)){char index[32];snprintf(index,sizeof(index),"%d",++count);assign(&entry(result.a,index,1)->value,string(full));}free(full);free(list[i]);
        }free(list);return result;
    }
    if(eq(name,"File.WriteContents") || eq(name,"File.AppendContents")) {const char *text=textof(a[1]);return file_result(file_write_all(path,text,strlen(text),eq(name,"File.AppendContents")));}
    size_t length=0;char *data=file_read_all(path,&length);
    if(eq(name,"File.ReadContents")){V result=string(data?data:"");free(data);return result;}
    if(eq(name,"File.CopyFile")){if(!data)return string("FAILED");int ok=file_write_all(textof(a[1]),data,length,0);free(data);return file_result(ok);}
    if(eq(name,"File.ReadLine")){
        if(!data)return string("");int line=clampi(num(a[1]),1,INT_MAX);char *start=data;while(--line && *start){char *end=strchr(start,'\n');start=end?end+1:start+strlen(start);}
        char *end=strchr(start,'\n');if(!end)end=start+strlen(start);if(end>start && end[-1]=='\r')end--;*end=0;V result=string(start);free(data);return result;
    }
    /* WriteLine replaces a 1-based line; InsertLine shifts the existing line. */
    if(!data){if(slim_path_kind(path))return string("FAILED");data=dupstr("");length=0;}
    int line=clampi(num(a[1]),1,1000000),current=1;char *start=data;
    while(current<line && *start){char *end=strchr(start,'\n');if(!end){start+=strlen(start);current++;break;}start=end+1;current++;}
    char *after=start;if(!eq(name,"File.InsertLine") && *after){char *end=strchr(after,'\n');after=end?end+1:after+strlen(after);}
    const char *text=textof(a[2]);size_t pre=(size_t)(start-data),padding=line>current?(size_t)(line-current):0;
    int separator=pre && data[pre-1]!='\n';size_t cap=pre+padding+strlen(text)+strlen(after)+3;char *out=mem(cap);memcpy(out,data,pre);size_t used=pre;
    if(separator)out[used++]='\n';while(padding--)out[used++]='\n';memcpy(out+used,text,strlen(text));used+=strlen(text);out[used++]='\n';strcpy(out+used,after);used+=strlen(after);
    int ok=file_write_all(path,out,used,0);free(out);free(data);return file_result(ok);
}
static V text_case(V value,int upper) {
    const char *p=textof(value);size_t cap=strlen(p)*4+1;char *out=mem(cap),*w=out;
    while(*p){unsigned c=codepoint(&p);c=upper?slim_unicode_upper(c):slim_unicode_lower(c);
        if(c<0x80)*w++=(char)c;else if(c<0x800){*w++=(char)(0xc0|(c>>6));*w++=(char)(0x80|(c&63));}
        else if(c<0x10000){*w++=(char)(0xe0|(c>>12));*w++=(char)(0x80|((c>>6)&63));*w++=(char)(0x80|(c&63));}
        else {*w++=(char)(0xf0|(c>>18));*w++=(char)(0x80|((c>>12)&63));*w++=(char)(0x80|((c>>6)&63));*w++=(char)(0x80|(c&63));}}
    *w=0;V result=string(out);free(out);return result;
}

static V property_get(const char * name) {
    if(eq(name,"File.LastError"))return string(file_error);
    if(eq(name,"Program.ArgumentCount"))return number(program_argc?program_argc-1:0);
    if(eq(name,"GraphicsWindow.FontBold"))return boolean(font_bold);
    if(eq(name,"GraphicsWindow.LastText"))return string(lasttext);
    if(eq(name,"TextWindow.BackgroundColor"))return string(console_background);
    if(eq(name,"TextWindow.Title"))return string(console_title);
    if(eq(name,"TextWindow.Left"))return number(console_left);
    if(eq(name,"TextWindow.Top"))return number(console_top);
    if(eq(name,"Clock.Millisecond")){struct timespec t;timespec_get(&t,TIME_UTC);return number(t.tv_nsec/1000000);}

    if (eq(name, "Controls.LastClickedButton")) return control_id(last_button);
    if (eq(name, "Controls.LastTypedTextBox")) return control_id(last_textbox);
    if (eq(name, "TextWindow.CursorLeft")) return number(cursor_left);
    if (eq(name, "TextWindow.CursorTop")) return number(cursor_top);
    if (eq(name, "Mouse.IsRightButtonDown")) return boolean(mouse_right);
    if (eq(name, "Timer.Interval")) return number(timer_interval);
    if (eq(name, "Mouse.MouseX") || eq(name, "Mouse.MouseY")) {
        graphics();
        int x, y;
        sd.GetGlobalMouseState(& x, & y);
        return number(eq(name, "Mouse.MouseX") ? x : y);
    }
    if (eq(name, "Clock.ElapsedMilliseconds")) {
        struct timespec t;
        slim_clock(& t);
        return number((t.tv_sec - epoch.tv_sec) * 1000. + (t.tv_nsec - epoch.tv_nsec) / 1e6);
    }
    if (eq(name, "Program.Directory")) {
        char path[4096];
        return string(getcwd(path, sizeof(path)) ? path : ".");
    }
    if (eq(name, "Desktop.Width") || eq(name, "Desktop.Height")) {
        int width, height; slim_desktop_size(&width, &height);
        return number(eq(name, "Desktop.Width") ? width : height);
    }
    if (eq(name, "GraphicsWindow.Top")) {
        if (gw) sd.GetWindowPosition(gw, & win_left, & win_top);
        return number(win_top);
    }
    if (eq(name, "GraphicsWindow.Left")) {
        if (gw) sd.GetWindowPosition(gw, & win_left, & win_top);
        return number(win_left);
    }
    if (eq(name, "GraphicsWindow.CanResize")) return boolean(can_resize);
    if (eq(name, "GraphicsWindow.FontSize")) return number(font_size);
    if (eq(name, "GraphicsWindow.FontItalic")) return boolean(font_italic);
    if (eq(name, "GraphicsWindow.FontName")) return string(font_name);
    if (eq(name, "graphicswindow.width")) return number(gw_w);
    if (eq(name, "graphicswindow.height")) return number(gw_h);
    if (eq(name, "graphicswindow.mousex")) return number(mouse_x);
    if (eq(name, "graphicswindow.mousey")) return number(mouse_y);
    if (eq(name, "graphicswindow.lastkey")) return string(lastkey);
    if (eq(name, "graphicswindow.title")) return string(gw_title);
    if (eq(name, "graphicswindow.penwidth")) return number(penwidth);
    if (eq(name, "graphicswindow.pencolor") || eq(name, "graphicswindow.brushcolor") || eq(name, "graphicswindow.backgroundcolor")) {
        char b[16];
        U32 c = eq(name, "graphicswindow.pencolor") ? pen : eq(name, "graphicswindow.brushcolor") ? brush : background;
        snprintf(b, sizeof(b), "#%06X", c & 0xffffff);
        return string(b);
    }
    if (eq(name, "mouse.isleftbuttondown")) return boolean(mouse_left);
    if (eq(name, "textwindow.foregroundcolor")) return string(fg_name);
    if (eq(name, "turtle.speed")) return number(turtle_speed);
    if (eq(name, "turtle.x")) return number(turtle_x);
    if (eq(name, "turtle.y")) return number(turtle_y);
    if (eq(name, "turtle.angle")) return number(turtle_angle);
    if (eq(name, "math.pi")) return number(3.141592653589793);
    if (!strncasecmp(name, "clock.", 6)) {
        time_t t = time(NULL);
        struct tm tmv;
        slim_localtime(& t, & tmv);
        const char * p = name + 6;
        if (eq(p,"WeekDay"))return number(tmv.tm_wday+1);
        if (eq(p, "hour")) return number(tmv.tm_hour);
        if (eq(p, "minute")) return number(tmv.tm_min);
        if (eq(p, "second")) return number(tmv.tm_sec);
        if (eq(p, "day")) return number(tmv.tm_mday);
        if (eq(p, "month")) return number(tmv.tm_mon + 1);
        if (eq(p, "year")) return number(tmv.tm_year + 1900);
        char b[80];
        strftime(b, sizeof(b), eq(p, "date") ? "%Y-%m-%d" : "%H:%M:%S", & tmv);
        return string(b);
    }
    fatal("Runtime line %d: unknown property %s", rt_line, name);
    return (V) { 0 };
}

static void property_set(const char * name, V v) {
    if(eq(name,"Mouse.MouseX") || eq(name,"Mouse.MouseY")){graphics();if(gw){int x=0,y=0;sd.GetGlobalMouseState(&x,&y);if(eq(name,"Mouse.MouseX"))x=clampi(num(v),-100000,100000);else y=clampi(num(v),-100000,100000);sd.WarpMouseGlobal(x,y);}return;}

    if(eq(name,"GraphicsWindow.FontBold")){font_bold=truth(v);return;}
    if(eq(name,"TextWindow.BackgroundColor")){snprintf(console_background,sizeof(console_background),"%s",textof(v));if(isatty(STDOUT_FILENO)||getenv("SLIM_COLOR")){U32 c=color(v);printf("\033[48;2;%u;%u;%um",(c>>16)&255,(c>>8)&255,c&255);console_colored=1;}return;}
    if(eq(name,"TextWindow.Title")){snprintf(console_title,sizeof(console_title),"%s",textof(v));slim_console_title(console_title);return;}
    if(eq(name,"TextWindow.Left")||eq(name,"TextWindow.Top")){if(eq(name,"TextWindow.Left"))console_left=clampi(num(v),-100000,100000);else console_top=clampi(num(v),-100000,100000);slim_console_position(console_left,console_top);return;}

    if (eq(name, "TextWindow.CursorLeft") || eq(name, "TextWindow.CursorTop")) {
        if (eq(name, "TextWindow.CursorLeft")) cursor_left = clampi(num(v), 0, 32766);
        else cursor_top = clampi(num(v), 0, 32766);
        if (isatty(STDOUT_FILENO) || getenv("SLIM_COLOR")) {
            printf("\033[%d;%dH", cursor_top+1, cursor_left+1); fflush(stdout);
        }
        return;
    }
    if (graphics_hidden && !gw) {
        if (eq(name, "GraphicsWindow.Width")) {
            gw_w = clampi(num(v), 1, 4096);
            return;
        }
        if (eq(name, "GraphicsWindow.Height")) {
            gw_h = clampi(num(v), 1, 4096);
            return;
        }
        if (eq(name, "GraphicsWindow.BackgroundColor")) {
            background = color(v);
            return;
        }
        if (eq(name, "GraphicsWindow.PenColor")) {
            pen = color(v);
            return;
        }
        if (eq(name, "GraphicsWindow.BrushColor")) {
            brush = color(v);
            return;
        }
        if (eq(name, "GraphicsWindow.PenWidth")) {
            penwidth = clampi(num(v), 1, 100);
            return;
        }
        if (eq(name, "GraphicsWindow.Title")) {
            snprintf(gw_title, sizeof(gw_title), "%s", textof(v));
            return;
        }
    }
    if (eq(name, "Timer.Interval")) {
        timer_interval = clampi(num(v), 1, 2147483000);
        timer_due = elapsed_ms() + timer_interval;
        return;
    }
    if (eq(name, "GraphicsWindow.FontSize")) {
        font_size = clampi(num(v), 1, 200);
        return;
    }
    if (eq(name, "GraphicsWindow.FontItalic")) {
        font_italic = truth(v);
        return;
    }
    if (eq(name, "GraphicsWindow.FontName")) {
        snprintf(font_name, sizeof(font_name), "%s", *textof(v) ? textof(v) : "Monospace");
        return;
    }
    if (eq(name, "GraphicsWindow.Left") || eq(name, "GraphicsWindow.Top")) {
        if (eq(name, "GraphicsWindow.Left")) win_left = clampi(num(v), - 100000, 100000);
        else win_top = clampi(num(v), - 100000, 100000);
        if (gw) sd.SetWindowPosition(gw, win_left, win_top);
        return;
    }
    if (eq(name, "GraphicsWindow.CanResize")) {
        can_resize = truth(v);
        if (gw) sd.SetWindowResizable(gw, can_resize);
        return;
    }
    if (eq(name, "textwindow.foregroundcolor")) {
        snprintf(fg_name, sizeof(fg_name), "%s", textof(v));
        if (isatty(STDOUT_FILENO) || getenv("SLIM_COLOR")) {
            console_colored = 1;
            U32 c = color(v);
            printf("\033[38;2;%u;%u;%um",(c >> 16) & 255,(c >> 8) & 255, c & 255);
            fflush(stdout);
        }
        return;
    }
    if (eq(name, "turtle.speed")) {
        turtle_speed = clampi(num(v), 1, 10);
        return;
    }
    if (eq(name, "turtle.x")) {
        graphics();
        turtle_x = num(v);
        dirty = 1;
        return;
    }
    if (eq(name, "turtle.y")) {
        graphics();
        turtle_y = num(v);
        dirty = 1;
        return;
    }
    if (eq(name, "turtle.angle")) {
        turtle_angle = num(v);
        dirty = 1;
        return;
    }
    if (eq(name, "graphicswindow.width") || eq(name, "graphicswindow.height")) {
        int w = gw_w, h = gw_h;
        if (eq(name, "graphicswindow.width")) w = clampi(num(v), 1, 4096);
        else h = clampi(num(v), 1, 4096);
        if (gw) {
            sd.SetWindowSize(gw, w, h);
            graphics_buffers(w, h);
        } else {
            gw_w = w;
            gw_h = h;
            graphics();
        }
        return;
    }
    graphics();
    if (eq(name, "graphicswindow.backgroundcolor")) {
        background = color(v);
        for (int i = 0; i < gw_w * gw_h; i++) canvas[i] = background;
        dirty = 1;
        return;
    }
    if (eq(name, "graphicswindow.pencolor")) {
        pen = color(v);
        return;
    }
    if (eq(name, "graphicswindow.brushcolor")) {
        brush = color(v);
        return;
    }
    if (eq(name, "graphicswindow.penwidth")) {
        penwidth = clampi(num(v), 1, 100);
        return;
    }
    if (eq(name, "graphicswindow.title")) {
        snprintf(gw_title, sizeof(gw_title), "%s", textof(v));
        sd.SetWindowTitle(gw, gw_title);
        return;
    }
    fatal("Runtime line %d: read-only or unknown property %s", rt_line, name);
}

static V read_console(int isnum) {
    size_t n = 0, cap = 128;
    char * s = mem(cap);
    for (;;) {
        if (gw || event_handlers[4]) {
            pump();
            if (rt_done) {
                free(s);
                return (V) { 0 };
            }
            struct timespec t = { 0, 8000000 };
            slim_sleep(& t, NULL);
        }
        int rc = slim_stdin_ready();
        if (rc < 0 && errno == EINTR) continue;
        if (rc < 0) break;
        if (!rc) continue;
        char c;
        ptrdiff_t got = read(STDIN_FILENO, & c, 1);
        if (got <= 0) break;
        if (c == '\n') break;
        if (c == '\r') continue;
        if (n + 1 >= cap) {
            cap *= 2;
            char * p = realloc(s, cap);
            if (!p) fatal("Out of memory");
            s = p;
        }
        s[n++] = c;
    }
    s[n] = 0;
    V v = string(s);
    free(s);
    return isnum ? number(num(v)) : v;
}

static Shape * shape_by(V v) {
    double n;
    if (!numeric(v, & n) || n < 1 || n > nshapes || floor(n) != n) return NULL;
    Shape * s = & shapes[(int) n - 1];
    return s->deleted ? NULL : s;
}

static void raster_text(double x, double y, double width, const char * text) {
    if(font_bold)slim_vector_text(canvas,gw_w,gw_h,x+1,y,width,text,font_size,font_italic,brush,font_name);
    if (slim_vector_text(canvas, gw_w, gw_h, x, y, width, text, font_size, font_italic, brush, font_name)) {
        dirty = 1;
        return;
    }
    int origin = clampi(x, - 100000, 100000), xx = origin, yy = clampi(y, - 100000, 100000), scale = font_size, advance = (scale + 1) / 2;
    if (advance < 1) advance = 1;
    while (* text) {
        unsigned cp = codepoint(& text);
        if (cp == '\n' || (width > 0 && xx + advance > origin + width && xx > origin)) {
            xx = origin;
            yy += scale + 2;
            if (cp == '\n') continue;
        }
        int gi = font_index(cp);
        for (int dy = 0; dy < scale; dy++) for (int dx = 0; dx < advance; dx++) if (glyphs[gi][dy * 16 / scale] & (128 >> (dx * 8 / advance))) {int px=xx+dx+(font_italic?(scale-dy)/4:0);pixel(canvas,px,yy+dy,brush);if(font_bold)pixel(canvas,px+1,yy+dy,brush);}
        xx += advance;
    }
    dirty = 1;
}

static V remove_array_value(const char * name, V key) {
    V * v = refvar(name, NULL, 0);
    if (!v->a) return (V) { 0 };
    if (v->a->refs > 1) {
        Arr * copy = array_copy(v->a);
        release(* v);
        v->a = copy;
    }
    const char * k = textof(key);
    Entry * * link = & v->a->bucket[hashkey(k)];
    while (* link) {
        Entry * e = * link;
        if (eq(e->key, k)) {
            * link = e->next;
            free(e->key);
            release(e->value);
            free(e);
            break;
        }
        link = & e->next;
    }
    return (V) { 0 };
}

/* Raster primitives retain local vertices, including negative coordinates. */
static double triangle_edge(double ax, double ay, double bx, double by, double x, double y) {
    return (bx-ax)*(y-ay)-(by-ay)*(x-ax);
}
static void raster_triangle(U32 *pixels, const double *p, U32 c, int fill, double width) {
    for (int i = 0; i < 6; i++) if (!isfinite(p[i])) return;
    double area = triangle_edge(p[0],p[1],p[2],p[3],p[4],p[5]);
    if (!fill || area == 0) {
        for (int i = 0; i < 3; i++) { int j = (i+1)%3; raster_line(pixels,p[2*i],p[2*i+1],p[2*j],p[2*j+1],c,width); }
        return;
    }
    int l = slim_clip_coordinate(floor(fmin(p[0],fmin(p[2],p[4]))),gw_w);
    int r = slim_clip_coordinate(ceil(fmax(p[0],fmax(p[2],p[4]))),gw_w);
    int t = slim_clip_coordinate(floor(fmin(p[1],fmin(p[3],p[5]))),gw_h);
    int b = slim_clip_coordinate(ceil(fmax(p[1],fmax(p[3],p[5]))),gw_h);
    for (int y = t; y < b; y++) for (int x = l; x < r; x++) {
        double a = triangle_edge(p[0],p[1],p[2],p[3],x+.5,y+.5);
        double d = triangle_edge(p[2],p[3],p[4],p[5],x+.5,y+.5);
        double e = triangle_edge(p[4],p[5],p[0],p[1],x+.5,y+.5);
        if ((a>=0 && d>=0 && e>=0) || (a<=0 && d<=0 && e<=0)) pixel(pixels,x,y,c);
    }
}
/* Temporarily bind the existing text rasterizer to the composition buffer.
 * No event dispatch occurs during composition. */
static void overlay_text(U32 *pixels, double x, double y, double width, const char *text,
                         int size, int italic, U32 color_value, const char *font) {
    U32 *saved = canvas, oldbrush = brush;
    int oldsize = font_size, olditalic = font_italic, oldbold=font_bold;
    char oldfont[256]; memcpy(oldfont,font_name,sizeof(oldfont));
    canvas = pixels; brush = color_value; font_size = size; font_italic = italic; font_bold=strstr(font," Bold")!=NULL;
    snprintf(font_name,sizeof(font_name),"%s",font);
    raster_text(x,y,width,text);
    canvas = saved; brush = oldbrush; font_size = oldsize; font_italic = olditalic; font_bold=oldbold;
    memcpy(font_name,oldfont,sizeof(font_name));
}
static void text_extent(const char *text, int size, int italic, const char *font, int *w, int *h) {
    if (slim_vector_measure(text,size,italic,font,w,h)) return;
    int count=0, longest=0, lines=1;
    while(*text) {unsigned cp=codepoint(&text);if(cp=='\n'){if(count>longest)longest=count;count=0;lines++;}else count++;}
    if(count>longest)longest=count;
    *w=longest*((size+1)/2)+(italic?size/4:0);*h=lines*(size+2);
}
static void shape_extra(U32 *pixels, const Shape *sh) {
    if (sh->kind == 3) {
        /* Render text to a transparent image so the same zoom/rotation path
         * used by image shapes also handles text. */
        int size = sh->text_size, w, h;
        text_extent(sh->text,size,sh->text_italic,sh->text_font,&w,&h);
        w=clampi((double)w+2,1,4096); h=clampi((double)h+2,1,4096);
        U32 *tmp = mem((size_t)w*h*4);
        int oldw = gw_w, oldh = gw_h; gw_w = w; gw_h = h;
        overlay_text(tmp,0,0,0,sh->text,size,sh->text_italic,sh->brush,sh->text_font);
        gw_w = oldw; gw_h = oldh;
        SlimImage image = {0};
        image.pixels = tmp; image.width = w; image.height = h;
        slim_image_draw_data(pixels,gw_w,gw_h,&image,sh->x,sh->y,w*sh->scale_x,h*sh->scale_y,sh->rotation);
        free(tmp); return;
    }
    int n = sh->kind == 1 ? 3 : 2;
    double p[6], l=sh->points[0], r=l, t=sh->points[1], b=t;
    for (int i=1;i<n;i++) { l=fmin(l,sh->points[2*i]); r=fmax(r,sh->points[2*i]); t=fmin(t,sh->points[2*i+1]); b=fmax(b,sh->points[2*i+1]); }
    double cx=(l+r)*sh->scale_x/2, cy=(t+b)*sh->scale_y/2;
    double angle=sh->rotation*0.017453292519943295, c=cos(angle), s=sin(angle);
    for (int i=0;i<n;i++) {
        double x=sh->points[2*i]*sh->scale_x-cx, y=sh->points[2*i+1]*sh->scale_y-cy;
        p[2*i]=sh->x+cx+c*x-s*y; p[2*i+1]=sh->y+cy+s*x+c*y;
    }
    if (n==2) raster_line(pixels,p[0],p[1],p[2],p[3],sh->pen,sh->penwidth);
    else { raster_triangle(pixels,p,sh->brush,1,1); raster_triangle(pixels,p,sh->pen,0,sh->penwidth); }
}
static void controls_render(void) {
    for (int i=0;i<ncontrols;i++) {
        Control *c=controls+i;
        if (c->deleted || c->hidden) continue;
        raster_rect(frame,c->x,c->y,c->w,c->h,c->kind==1 ? (control_pressed==i ? 0xffccccccu : 0xffeeeeeeu) : 0xffffffffu,1,1);
        raster_rect(frame,c->x,c->y,c->w,c->h,control_focus==i ? 0xff2878d0u : 0xff666666u,0,1);
        /* Text is composed separately and clipped to the control interior. */
        U32 *tmp=mem((size_t)gw_w*gw_h*4);
        memcpy(tmp,frame,(size_t)gw_w*gw_h*4);
        const char *display=c->text;
        size_t view_start=0;
        if (c->kind==2 && !c->multiline) {
            /* Keep the caret visible when text is wider than the box. */
            size_t start=0; int visible=clampi((c->w-12)/fmax(1,c->size),1,4096);
            const char *walk=c->text; int before=0;
            while ((size_t)(walk-c->text)<c->caret && *walk) { codepoint(&walk); before++; }
            walk=c->text;
            for (int j=0;j<before-visible;j++) codepoint(&walk);
            start=(size_t)(walk-c->text); display=c->text+start;view_start=start;
        }
        if(c->select_all && control_focus==i) raster_rect(tmp,c->x+3,c->y+2,c->w-6,c->h-4,0xff2878d0u,1,1);
        overlay_text(tmp,c->x+5,c->y+4,c->multiline?c->w-12:0,display,c->size,c->italic,c->select_all && control_focus==i?0xffffffffu:c->color,c->font);
        int l=clampi(c->x+2,0,gw_w), r=clampi(c->x+c->w-2,0,gw_w), t=clampi(c->y+2,0,gw_h), b=clampi(c->y+c->h-2,0,gw_h);
        for (int y=t;y<b;y++) for (int x=l;x<r;x++) frame[y*gw_w+x]=tmp[y*gw_w+x];
        free(tmp);
        if (control_focus==i && c->kind==2 && !c->select_all) {
            size_t length=c->caret-view_start;
            char *prefix=mem(length+1);memcpy(prefix,display,length);
            int width,height;text_extent(prefix,c->size,c->italic,c->font,&width,&height);free(prefix);
            double x=fmin(c->x+c->w-3,c->x+5+width);
            raster_line(frame,x,c->y+3,x,c->y+c->h-4,0xff2878d0u,1);
        }
    }
}
static int control_hit(int x,int y) {
    for (int i=ncontrols-1;i>=0;i--) { Control *c=controls+i;
        if (!c->hidden && !c->deleted && x>=c->x && y>=c->y && x<c->x+c->w && y<c->y+c->h) return i;
    }
    return -1;
}
static void controls_event(const Event *e) {
    if ((e->type==0x401u || e->type==0x402u) && e->button.button==1) {
        int hit=control_hit(e->button.x,e->button.y);
        if (e->type==0x401u) { control_focus=hit; control_pressed=hit; if(hit>=0) controls[hit].caret=strlen(controls[hit].text); }
        else { int clicked=control_pressed; control_pressed=-1;
            if (hit>=0 && clicked==hit && controls[hit].kind==1) { last_button=hit; invoke_event(6); }
        }
        dirty=1; return;
    }
    int i=control_focus;
    if (e->type==0x300u && e->key.keysym.sym==9 && ncontrols) {
        for (int j=1;j<=ncontrols;j++) { int next=(i+j+ncontrols)%ncontrols; if (!controls[next].deleted && !controls[next].hidden) { control_focus=next; dirty=1; break; } }
        return;
    }
    if (i<0 || controls[i].deleted || controls[i].hidden) return;
    Control *c=controls+i;
    if (c->kind==1) { if(e->type==0x300u && !e->key.repeat && (e->key.keysym.sym==13 || e->key.keysym.sym==32)) {last_button=i; invoke_event(6);} return; }
    int changed=0;
    if (e->type==0x303u) {
        size_t n=strlen(c->text), add=strlen(e->text.text);
        if (c->select_all) { c->text[0]=0; n=c->caret=0; c->select_all=0; }
        if (n+add<=65536) { char *text=realloc(c->text,n+add+1); if(!text) fatal("Out of memory"); c->text=text;
            memmove(text+c->caret+add,text+c->caret,n-c->caret+1); memcpy(text+c->caret,e->text.text,add); c->caret+=add; changed=add!=0;
        }
    } else if (e->type==0x300u) {
        int k=e->key.keysym.sym;
        if ((e->key.keysym.mod & 0xc0) && (k=='a' || k=='A')) c->select_all=1;
        else if(k==13 && c->multiline){size_t n=strlen(c->text);char *text=realloc(c->text,n+2);if(!text)fatal("Out of memory");c->text=text;memmove(text+c->caret+1,text+c->caret,n-c->caret+1);text[c->caret++]='\n';changed=1;}
        else if(k==8 || k==127) {
            size_t start=c->caret,end=start;
            if(c->select_all) {start=0;end=strlen(c->text);c->select_all=0;}
            else if(k==8 && start) {start--;while(start && ((unsigned char)c->text[start]&0xc0)==0x80) start--;}
            else if(k==127 && c->text[end]) {const char *p=c->text+end;codepoint(&p);end=(size_t)(p-c->text);}
            if(end>start) {memmove(c->text+start,c->text+end,strlen(c->text+end)+1);c->caret=start;changed=1;}
        } else if(k==1073741904) {if(c->caret) {c->caret--;while(c->caret && ((unsigned char)c->text[c->caret]&0xc0)==0x80)c->caret--;}c->select_all=0;}
        else if(k==1073741903) {const char *p=c->text+c->caret;if(*p)codepoint(&p);c->caret=(size_t)(p-c->text);c->select_all=0;}
        else if(k==1073741898) {c->caret=0;c->select_all=0;}
        else if(k==1073741901) {c->caret=strlen(c->text);c->select_all=0;}
    }
    dirty=1;
    if(changed) {last_textbox=i;invoke_event(7);}
}
static V controls_builtin(const char *name, V *a) {
    if (eq(name,"Controls.AddButton") || eq(name,"Controls.AddTextBox") || eq(name,"Controls.AddMultiLineTextBox")) {
        int button=eq(name,"Controls.AddButton");
        if(ncontrols==ccontrols) {ccontrols=ccontrols?ccontrols*2:32;Control *p=realloc(controls,(size_t)ccontrols*sizeof(*p));if(!p)fatal("Out of memory");controls=p;}
        Control c={0};c.kind=button?1:2;c.multiline=eq(name,"Controls.AddMultiLineTextBox");c.text=dupstr(button?textof(a[0]):"");
        c.x=num(a[button?1:0]);c.y=num(a[button?2:1]);c.size=font_size;c.italic=font_italic;c.color=brush;
        snprintf(c.font,sizeof(c.font),"%.240s%s",font_name,font_bold?" Bold":"");
        c.w=button?fmax(60,strlen(c.text)*font_size*.65+20):160;c.h=c.multiline?100:font_size+14;
        c.caret=strlen(c.text);controls[ncontrols++]=c;sd.StartTextInput();dirty=1;return control_id(ncontrols-1);
    }
    int i=control_index(a[0]);Control *c=i>=0?controls+i:NULL;
    if(eq(name,"Controls.GetButtonCaption"))return string(c && c->kind==1?c->text:"");
    if(eq(name,"Controls.SetButtonCaption") && c && c->kind==1){free(c->text);c->text=dupstr(textof(a[1]));dirty=1;return (V){0};}
    if(eq(name,"Controls.GetTextBoxText")) return string(c && c->kind==2?c->text:"");
    if(!c)return (V){0};
    if(eq(name,"Controls.SetTextBoxText") && c->kind==2) {free(c->text);c->text=dupstr(textof(a[1]));c->caret=strlen(c->text);c->select_all=0;last_textbox=i;dirty=1;invoke_event(7);return (V){0};}
    else if(eq(name,"Controls.SetSize")) {c->w=clampi(num(a[1]),1,4096);c->h=clampi(num(a[2]),1,4096);}
    else if(eq(name,"Controls.Move")) {c->x=num(a[1]);c->y=num(a[2]);}
    else if(eq(name,"Controls.Remove")) {c->deleted=1;free(c->text);c->text=NULL;}
    else if(eq(name,"Controls.HideControl")) c->hidden=1;
    else if(eq(name,"Controls.ShowControl")) c->hidden=0;
    if(c->deleted || c->hidden) {if(control_focus==i)control_focus=-1;if(control_pressed==i)control_pressed=-1;}
    dirty=1;return (V){0};
}


/* Common Music Macro Language notes, accidentals, octave, length and tempo. */
static void slim_music(const char *notes) {
    int octave=4,length=4,tempo=120,articulation=0;
    while(*notes && !rt_done){int c=toupper((unsigned char)*notes++);if(isspace(c))continue;
        if(c=='<'){if(octave>0)octave--;continue;}if(c=='>'){if(octave<8)octave++;continue;}
        if(c=='M'){int mode=toupper((unsigned char)*notes);if(mode){notes++;articulation=mode=='S'?1:mode=='L'?2:0;}continue;}
        if(c=='O'||c=='L'||c=='T'){char *end;long n=strtol(notes,&end,10);if(end==notes)continue;notes=end;if(c=='O')octave=clampi(n,0,8);if(c=='L')length=clampi(n,1,64);if(c=='T')tempo=clampi(n,32,255);continue;}
        int semitone=c=='C'?0:c=='D'?2:c=='E'?4:c=='F'?5:c=='G'?7:c=='A'?9:c=='B'?11:-1;
        if(semitone<0 && c!='P' && c!='R' && c!='N')continue;
        if(*notes=='#'||*notes=='+'){semitone++;notes++;}else if(*notes=='-'){semitone--;notes++;}
        char *end;long n=strtol(notes,&end,10);int duration=length;double frequency=0;
        if(c=='N'){if(end==notes)continue;notes=end;if(n>0)frequency=440*pow(2,((double)n-46)/12);}
        else {if(end!=notes){duration=clampi(n,1,64);notes=end;}if(c!='P'&&c!='R')frequency=440*pow(2,(octave*12+semitone-57)/12.);}
        double seconds=240.0/tempo/duration,extra=seconds/2;while(*notes=='.'){seconds+=extra;extra/=2;notes++;}
        if(!frequency || !slim_audio_open()){delay_ms(seconds*1000);continue;}
        SlimSound tone={0};tone.frames=(size_t)(seconds*48000);tone.samples=mem(tone.frames*2*sizeof(float));
        double gate=articulation==2?1:articulation==1?.75:.875;
        for(size_t i=0;i<tone.frames;i++){double t=(double)i/48000,envelope=fmin(1,t/.005)*fmax(0,fmin(1,(seconds*gate-t)/.01));float value=(float)(.2*sin(6.283185307179586*frequency*t)*envelope);tone.samples[2*i]=tone.samples[2*i+1]=value;}
        int voice=slim_sound_start(&tone);while(!rt_done && slim_voice_active(voice))delay_ms(5);
        /* Detach a voice before releasing its samples if execution was stopped. */
        slim_media_sdl.LockAudioDevice(slim_audio_device);for(size_t i=0;i<64;i++)if(slim_voices[i].sound==&tone)slim_voices[i].sound=NULL;slim_media_sdl.UnlockAudioDevice(slim_audio_device);free(tone.samples);
    }
}

static V read_key(void){
    char bytes[5]={0};int count=0,needed=1;slim_key_mode(1);
    while(!rt_done && count<needed){pump();int ready=slim_stdin_ready();if(ready<0 && errno==EINTR)continue;if(ready<0)break;if(!ready)continue;
        unsigned char c;if(read(STDIN_FILENO,&c,1)!=1)break;bytes[count++]=(char)c;if(count==1)needed=c<128?1:(c&0xe0)==0xc0?2:(c&0xf0)==0xe0?3:(c&0xf8)==0xf0?4:1;
    }slim_key_mode(0);return string(bytes);
}
static V builtin(const char * name, int argc, V * a) {
    if(eq(name,"Desktop.SetWallPaper")){if(!slim_set_wallpaper(textof(a[0])))fputs("Slim Basic: wallpaper could not be set (requires Windows or a GNOME/Cinnamon desktop with gsettings).\n",stderr);return (V){0};}
    if (!strncasecmp(name,"File.",5)) return file_builtin(name,a);
    if (eq(name,"Network.GetWebPageContents") || eq(name,"Network.DownloadFile")) {
        const char *url=textof(a[0]);if(strncmp(url,"http://",7) && strncmp(url,"https://",8))return string("");
        SlimMediaBuffer b={0};if(!slim_network_fetch(url,&b)){free(b.data);return string("");}
        V result;
        if(eq(name,"Network.DownloadFile")){char path[PATH_MAX];int ok=slim_temp_file(path,sizeof(path));if(ok && !file_write_all(path,(char*)b.data,b.size,0)){slim_unlink(path);ok=0;}result=string(ok?path:"");}
        else {char *text=mem(b.size+1);memcpy(text,b.data,b.size);result=string(text);free(text);}free(b.data);return result;
    }
    if (eq(name,"Program.GetArgument")){int i=clampi(num(a[0]),0,INT_MAX);return string(i>0 && i<program_argc?program_argv[i]:"");}
    if (eq(name,"Math.NaturalLog"))return number(log(num(a[0])));
    if (eq(name,"Math.Log"))return number(log10(num(a[0])));
    if (eq(name,"Math.Tan"))return number(tan(num(a[0])));
    if (eq(name,"Math.ArcSin"))return number(asin(num(a[0])));
    if (eq(name,"Math.ArcCos"))return number(acos(num(a[0])));
    if (eq(name,"Math.ArcTan"))return number(atan(num(a[0])));
    if (eq(name,"Math.DoubleToDecimal"))return number(num(a[0]));
    if (eq(name,"Text.ConvertToLowerCase") || eq(name,"Text.ConvertToUpperCase"))return text_case(a[0],eq(name,"Text.ConvertToUpperCase"));
    if (eq(name,"Text.StartsWith") || eq(name,"Text.EndsWith")){const char *x=textof(a[0]),*y=textof(a[1]);size_t n=strlen(x),m=strlen(y);return boolean(n>=m && !memcmp(x+(eq(name,"Text.EndsWith") && n>=m?n-m:0),y,m));}
    if (eq(name,"Text.GetSubTextToEnd"))return builtin("Text.GetSubText",3,(V[]){a[0],a[1],number(INT_MAX)});
    if (eq(name,"Array.IsArray"))return boolean(a[0].a!=NULL);
    if (eq(name,"Array.ContainsIndex"))return boolean(a[0].a && entry(a[0].a,textof(a[1]),0)!=NULL);
    if (eq(name,"Array.ContainsValue")){if(a[0].a)for(int i=0;i<127;i++)for(Entry *e=a[0].a->bucket[i];e;e=e->next)if(truth(binary("=",e->value,a[1])))return boolean(1);return boolean(0);}
    if (eq(name,"Array.GetAllIndices")){V result={0};result.kind=3;result.a=array_new();track(result);int count=0;if(a[0].a)for(int i=0;i<127;i++)for(Entry *e=a[0].a->bucket[i];e;e=e->next){char key[32];snprintf(key,sizeof(key),"%d",++count);assign(&entry(result.a,key,1)->value,string(e->key));}return result;}
    if (eq(name,"Array.RemoveValue"))return remove_array_value(textof(a[0]),a[1]);
    if (eq(name,"TextWindow.Show")){console_visible=1;slim_console_window(1);return (V){0};}
    if (eq(name,"TextWindow.Hide")){console_visible=0;slim_console_window(0);return (V){0};}
    if (eq(name,"TextWindow.VerifyAccess"))return (V){0};
    if(eq(name,"TextWindow.ReadKey"))return read_key();
    if (eq(name,"TextWindow.Pause") || eq(name,"TextWindow.PauseIfVisible") || eq(name,"TextWindow.PauseWithoutMessage")){
        if(!eq(name,"TextWindow.PauseIfVisible") || console_visible){if(!eq(name,"TextWindow.PauseWithoutMessage"))fputs("Press any key to continue...",stdout);read_key();}return (V){0};}
    if (eq(name,"Mouse.HideCursor") || eq(name,"Mouse.ShowCursor")){graphics();sd.ShowCursor(eq(name,"Mouse.ShowCursor"));return (V){0};}
    if (eq(name,"ImageList.GetWidthOfImage") || eq(name,"ImageList.GetHeightOfImage")){int id=slim_image_load(textof(a[0]));return number(id?(eq(name,"ImageList.GetWidthOfImage")?slim_images[id-1].width:slim_images[id-1].height):0);}
    if (eq(name,"Shapes.GetOpacity") || eq(name,"Shapes.SetOpacity")){Shape *s=shape_by(a[0]);if(eq(name,"Shapes.GetOpacity"))return number(s?s->opacity:0);if(s){s->opacity=clampi(num(a[1]),0,100);dirty=1;}return (V){0};}
    if (eq(name,"Sound.PlayAndWait")){SlimSound *s=slim_audio_open()?slim_sound_load(textof(a[0])):NULL;int voice=s?slim_sound_start(s):0;while(!rt_done && slim_voice_active(voice))delay_ms(5);return (V){0};}
    if (eq(name,"Sound.Pause")){slim_sound_pause(textof(a[0]));return (V){0};}
    if (eq(name,"Sound.PlayMusic")){slim_music(textof(a[0]));return (V){0};}
    if (eq(name,"Turtle.MoveTo")){graphics();double x=num(a[0]),y=num(a[1]);double dx=x-turtle_x,dy=y-turtle_y;if(dx || dy)turtle_angle=atan2(dx,-dy)*57.29577951308232;return builtin("Turtle.Move",1,(V[]){number(hypot(dx,dy))});}

    (void) argc;
    if (eq(name, "Math.GetRadians")) return number(num(a[0])*0.017453292519943295);
    if (eq(name, "Math.GetDegrees")) return number(num(a[0])/0.017453292519943295);
    if (eq(name, "Text.GetCharacterCode")) {
        const char *t = textof(a[0]); return number(*t ? codepoint(&t) : 0);
    }
    if (eq(name, "Text.GetCharacter")) {
        double value = num(a[0]);
        if (!isfinite(value) || value < 1 || value > 0x10ffff) return string("");
        unsigned c = (unsigned)value; char b[5] = {0};
        if (c >= 0xd800 && c <= 0xdfff) return string("");
        if (c < 0x80) b[0] = (char)c;
        else if (c < 0x800) { b[0] = 0xc0 | (c>>6); b[1] = 0x80 | (c&63); }
        else if (c < 0x10000) { b[0] = 0xe0 | (c>>12); b[1] = 0x80 | ((c>>6)&63); b[2] = 0x80 | (c&63); }
        else { b[0] = 0xf0 | (c>>18); b[1] = 0x80 | ((c>>12)&63); b[2] = 0x80 | ((c>>6)&63); b[3] = 0x80 | (c&63); }
        return string(b);
    }
    if (eq(name, "Stack.GetCount")) {
        Entry *e = stacks ? entry(stacks, textof(a[0]), 0) : NULL;
        Entry *count = e && e->value.a ? entry(e->value.a, "count", 0) : NULL;
        return number(count ? num(count->value) : 0);
    }
    if (eq(name, "Timer.Pause")) {
        timer_paused = 1;
        return (V) { 0 };
    }
    if (eq(name, "Timer.Resume")) {
        timer_paused = 0;
        timer_due = elapsed_ms() + timer_interval;
        return (V) { 0 };
    }
    if (eq(name, "Text.IsSubText")) return boolean(strstr(textof(a[0]), textof(a[1])) != NULL);
    if (eq(name, "Text.GetIndexOf")) {
        const char * hay = textof(a[0]), * hit = strstr(hay, textof(a[1]));
        if (!hit) return number(0);
        int n = 1;
        while (hay < hit) {
            codepoint(& hay);
            n++;
        }
        return number(n);
    }
    if (eq(name, "Math.Max")) return number(fmax(num(a[0]), num(a[1])));
    if (eq(name, "Math.Min")) return number(fmin(num(a[0]), num(a[1])));
    if (eq(name, "Text.Append")) {
        const char * x = textof(a[0]), * y = textof(a[1]);
        char * b = mem(strlen(x) + strlen(y) + 1);
        strcpy(b, x);
        strcat(b, y);
        V v = string(b);
        free(b);
        return v;
    }
    if (eq(name, "Text.GetLength")) {
        const char * x = textof(a[0]);
        int n = 0;
        while (* x) {
            codepoint(& x);
            n++;
        }
        return number(n);
    }
    if (eq(name, "Text.GetSubText")) {
        const char * x = textof(a[0]);
        int start = clampi(num(a[1]), 1, INT_MAX), count = clampi(num(a[2]), 0, INT_MAX);
        while (* x &&-- start) codepoint(& x);
        const char * end = x;
        while (* end && count--) codepoint(& end);
        char * b = mem((size_t)(end - x) + 1);
        memcpy(b, x,(size_t)(end - x));
        V v = string(b);
        free(b);
        return v;
    }
    if (eq(name, "Array.GetItemCount")) {
        int count = 0;
        if (a[0].a) for (int i = 0; i < 127; i++) for (Entry * e = a[0].a->bucket[i]; e; e = e->next) count++;
        return number(count);
    }
    if (eq(name, "Array.SetValue") || eq(name, "Array.GetValue")) {
        V *v=refvar(textof(a[0]),NULL,0);
        if(!v->a){if(eq(name,"Array.GetValue"))return (V){0};assign(v,(V){0});v->a=array_new();v->kind=3;}
        else if(eq(name,"Array.SetValue") && v->a->refs>1){Arr *copy=array_copy(v->a);release(*v);v->a=copy;}
        Entry * e = entry(v->a, textof(a[1]), eq(name, "Array.SetValue"));
        if (eq(name, "Array.SetValue")) {
            assign(& e->value, a[2]);
            return (V) { 0 };
        }
        return e ? hold(e->value) :(V) { 0 };
    }
    if (eq(name, "Sound.Play")) { slim_sound_play(textof(a[0])); return (V){0}; }
    if (eq(name, "Sound.Stop")) { slim_sound_stop(textof(a[0])); return (V){0}; }
    if (eq(name, "Sound.PlayClick")) { slim_sound_click(); return (V){0}; }
    if (eq(name, "Sound.PlayClickAndWait")) {
        int voice = slim_sound_start_click();
        while (!rt_done && slim_voice_active(voice)) delay_ms(5);
        return (V){0};
    }
    if (!strncasecmp(name, "Sound.Play", 10)) {
        int effect = !strncasecmp(name+10, "BellRing", 8) ? 0 : 1;
        int voice = slim_sound_effect(effect);
        if (strstr(name, "AndWait") || strstr(name, "andwait") || eq(name, "Sound.PlayBellRingAndWait") || eq(name, "Sound.PlayChimeAndWait") || eq(name, "Sound.PlayChimesAndWait"))
            while (!rt_done && slim_voice_active(voice)) delay_ms(5);
        return (V){0};
    }
    if (eq(name, "Shapes.Rotate")) {
        Shape *shape = shape_by(a[0]);
        if (shape && isfinite(num(a[1]))) { shape->rotation = fmod(num(a[1]), 360.0); dirty = 1; }
        return (V){0};
    }
    if (eq(name, "ImageList.LoadImage")) {
        int image = slim_image_load(textof(a[0]));
        if (!image) return string("");
        char id[32]; snprintf(id, sizeof(id), "Image%d", image); return string(id);
    }
    if(eq(name,"GraphicsWindow.GetPixel")){graphics();int x=clampi(num(a[0]),-1,gw_w),y=clampi(num(a[1]),-1,gw_h);if(x<0||x>=gw_w||y<0||y>=gw_h)return string("");char b[16];snprintf(b,sizeof(b),"#%06X",canvas[y*gw_w+x]&0xffffff);return string(b);}
    if (eq(name, "GraphicsWindow.GetColorFromRGB")) {
        char b[16];
        snprintf(b, sizeof(b), "#%02X%02X%02X", clampi(num(a[0]), 0, 255), clampi(num(a[1]), 0, 255), clampi(num(a[2]), 0, 255));
        return string(b);
    }
    if (eq(name, "textwindow.write") || eq(name, "textwindow.writeline")) {
        const char *out = textof(a[0]), *walk = out;
        while (*walk) {
            unsigned c = codepoint(&walk);
            if (c == '\n') { cursor_top++; cursor_left = 0; }
            else if (c == '\r') cursor_left = 0;
            else if (c == '\t') cursor_left = (cursor_left/8+1)*8;
            else if (c == '\b') { if (cursor_left) cursor_left--; }
            else cursor_left++;
        }
        if (eq(name, "textwindow.writeline")) { cursor_top++; cursor_left = 0; }
        fputs(out, stdout);
        if (eq(name, "textwindow.writeline")) fputc('\n', stdout);
        fflush(stdout);
        return (V) { 0 };
    }
    if (eq(name, "textwindow.read") || eq(name, "textwindow.readnumber")) return read_console(eq(name, "textwindow.readnumber"));
    if (eq(name, "textwindow.clear")) {
        cursor_left = cursor_top = 0;
        if (isatty(1) || getenv("SLIM_COLOR")) fputs("\033[2J\033[H", stdout);
        return (V) { 0 };
    }
    if (eq(name, "program.delay")) {
        delay_ms(num(a[0]));
        return (V) { 0 };
    }
    if (eq(name, "program.end")) {
        rt_done = 1;
        return (V) { 0 };
    }
    if (eq(name, "math.remainder")) {
        double y = num(a[1]);
        if (!y) fatal("Runtime line %d: remainder by zero", rt_line);
        return number(fmod(num(a[0]), y));
    }
    if (eq(name, "math.sin")) return number(sin(num(a[0])));
    if (eq(name, "math.cos")) return number(cos(num(a[0])));
    if (eq(name, "math.squareroot")) return number(sqrt(num(a[0])));
    if (eq(name, "math.abs")) return number(fabs(num(a[0])));
    if (eq(name, "math.floor")) return number(floor(num(a[0])));
    if (eq(name, "math.ceiling")) return number(ceil(num(a[0])));
    if (eq(name, "math.round")) return number(round(num(a[0])));
    if (eq(name, "math.power")) return number(pow(num(a[0]), num(a[1])));
    if (eq(name, "math.getrandomnumber")) {
        int max = clampi(num(a[0]), 1, INT_MAX);
        return number(1 + floor(((double) rand() / ((double) RAND_MAX + 1)) * max));
    }
    if (eq(name, "stack.pushvalue")) {
        if (!stacks) stacks = array_new();
        V * v = & entry(stacks, textof(a[0]), 1)->value;
        if (!v->a) {
            v->a = array_new();
            v->kind = 3;
        }
        V * count = & entry(v->a, "count", 1)->value;
        int n = (int) num(* count) + 1;
        char key[32];
        snprintf(key, sizeof(key), "%d", n);
        assign(& entry(v->a, key, 1)->value, a[1]);
        assign(count, number(n));
        return (V) { 0 };
    }
    if (eq(name, "stack.popvalue")) {
        if (!stacks) return (V) { 0 };
        Entry * e = entry(stacks, textof(a[0]), 0);
        if (!e || !e->value.a) return (V) { 0 };
        Arr * ar = e->value.a;
        V * count = & entry(ar, "count", 1)->value;
        int n = (int) num(* count);
        if (!n) return (V) { 0 };
        char key[32];
        snprintf(key, sizeof(key), "%d", n);
        V * p = & entry(ar, key, 1)->value;
        V v = hold(* p);
        assign(p,(V) { 0 });
        assign(count, number(n - 1));
        return v;
    }
    if (eq(name, "flickr.getrandompicture") || eq(name, "flickr.getpictureofmoment")) {
        fprintf(stderr, "Unsupported platform/network feature: %s (ignored)\n", name);
        return string("");
    }
    if (eq(name, "graphicswindow.getrandomcolor")) {
        char b[16];
        snprintf(b, sizeof(b), "#%06X",((unsigned) rand() ^ (unsigned) rand() << 12) & 0xffffff);
        return string(b);
    }
    if (eq(name, "GraphicsWindow.Hide")) {
        graphics_hidden = 1;
        if (gw) sd.HideWindow(gw);
        return (V) { 0 };
    }
    if (eq(name, "GraphicsWindow.Show")) graphics_hidden = 0;
    graphics();
    if (rt_done) return (V) { 0 };
    if (eq(name, "GraphicsWindow.Hide")) {
        sd.HideWindow(gw);
        return (V) { 0 };
    }
    if (eq(name, "GraphicsWindow.DrawText") || eq(name, "GraphicsWindow.DrawBoundText")) {
        int bound = eq(name, "GraphicsWindow.DrawBoundText");
        raster_text(num(a[0]), num(a[1]), bound ? num(a[2]) : 0, textof(a[bound ? 3 : 2]));
        return (V) { 0 };
    }
    if (eq(name, "GraphicsWindow.DrawImage") || eq(name, "GraphicsWindow.DrawResizedImage")) {
        int image = slim_image_load(textof(a[0]));
        if (image) {
            int resized = eq(name, "GraphicsWindow.DrawResizedImage");
            slim_image_draw(canvas, gw_w, gw_h, image, num(a[1]), num(a[2]),
                resized ? num(a[3]) : slim_images[image-1].width,
                resized ? num(a[4]) : slim_images[image-1].height, 0);
            dirty = 1;
        }
        return (V){0};
    }
    if (!strncasecmp(name, "Controls.", 9)) return controls_builtin(name, a);
    if (eq(name, "Shapes.AddTriangle") || eq(name, "Shapes.AddLine") || eq(name, "Shapes.AddText")) {
        V id = builtin("Shapes.AddRectangle", 2, (V[]){number(1), number(1)});
        Shape *sh = shape_by(id);
        sh->kind = eq(name, "Shapes.AddTriangle") ? 1 : eq(name, "Shapes.AddLine") ? 2 : 3;
        sh->scale_x = sh->scale_y = 1;
        if (sh->kind == 3) {
            sh->text = dupstr(textof(a[0])); sh->text_size = font_size; sh->text_italic = font_italic;
            snprintf(sh->text_font, sizeof(sh->text_font), "%.240s%s", font_name,font_bold?" Bold":"");
        } else {
            int count = sh->kind == 1 ? 6 : 4;
            for (int i = 0; i < count; i++) sh->points[i] = num(a[i]);
            double l = sh->points[0], r = l, t = sh->points[1], b = t;
            for (int i = 2; i < count; i += 2) { l = fmin(l, sh->points[i]); r = fmax(r, sh->points[i]); t = fmin(t, sh->points[i+1]); b = fmax(b, sh->points[i+1]); }
            sh->zx = sh->w = r-l; sh->zy = sh->h = b-t;
        }
        return id;
    }
    if (eq(name, "Shapes.SetText") || eq(name, "Shapes.HideShape") || eq(name, "Shapes.ShowShape")) {
        Shape *sh = shape_by(a[0]);
        if (sh) {
            if (eq(name, "Shapes.SetText")) { if (sh->kind == 3) { free(sh->text); sh->text = dupstr(textof(a[1])); } }
            else sh->hidden = eq(name, "Shapes.HideShape");
            dirty = 1;
        }
        return (V){0};
    }
    if (eq(name, "GraphicsWindow.FillTriangle") || eq(name, "GraphicsWindow.DrawTriangle")) {
        double points[6]; for (int i = 0; i < 6; i++) points[i] = num(a[i]);
        raster_triangle(canvas, points, eq(name, "GraphicsWindow.FillTriangle") ? brush : pen, eq(name, "GraphicsWindow.FillTriangle"), penwidth);
        dirty = 1; return (V){0};
    }
    if (eq(name, "Shapes.AddImage")) {
        int image = slim_image_load(textof(a[0]));
        if (!image) return string("");
        V id = builtin("Shapes.AddRectangle", 2, (V[]){number(slim_images[image-1].width), number(slim_images[image-1].height)});
        shape_by(id)->image = image;
        return id;
    }
    if (eq(name, "Shapes.Remove")) {
        Shape * sh = shape_by(a[0]);
        if (!sh) return (V) { 0 };
        free(sh->text); sh->text = NULL;
        sh->deleted = 1;
        sh->w = sh->h = 0;
        sh->active = 0;
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "Shapes.Zoom")) {
        Shape * sh = shape_by(a[0]);
        if (!sh) return (V) { 0 };
        sh->scale_x = fabs(num(a[1])); sh->scale_y = fabs(num(a[2]));
        sh->w = fabs(sh->zx * num(a[1]));
        sh->h = fabs(sh->zy * num(a[2]));
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "graphicswindow.show")) {
        sd.ShowWindow(gw);
        return (V) { 0 };
    }
    if (eq(name, "graphicswindow.showmessage")) {
        if (sd.ShowSimpleMessageBox(0x40u, textof(a[1]), textof(a[0]), gw) != 0) fprintf(stderr, "%s: %s\n", textof(a[1]), textof(a[0]));
        return (V) { 0 };
    }
    if (eq(name, "graphicswindow.clear")) {
        for (int i = 0; i < nshapes; i++) {
            free(shapes[i].text); shapes[i].text = NULL;
            shapes[i].deleted = 1;
            shapes[i].active = 0;
        }
        for (int i = 0; i < ncontrols; i++) { controls[i].deleted = 1; free(controls[i].text); controls[i].text = NULL; }
        control_focus = control_pressed = last_button = last_textbox = -1;
        for (int i = 0; i < gw_w * gw_h; i++) canvas[i] = background;
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "graphicswindow.setpixel")) {
        pixel(canvas, clampi(num(a[0]), - 100000, 100000), clampi(num(a[1]), - 100000, 100000), color(a[2]));
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "graphicswindow.drawline")) {
        raster_line(canvas, num(a[0]), num(a[1]), num(a[2]), num(a[3]), pen, penwidth);
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "graphicswindow.drawrectangle") || eq(name, "graphicswindow.fillrectangle")) {
        int fill = eq(name, "graphicswindow.fillrectangle");
        raster_rect(canvas, num(a[0]), num(a[1]), num(a[2]), num(a[3]), fill ? brush : pen, fill, penwidth);
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "graphicswindow.drawellipse") || eq(name, "graphicswindow.fillellipse")) {
        int fill = eq(name, "graphicswindow.fillellipse");
        raster_ellipse(canvas, num(a[0]), num(a[1]), num(a[2]), num(a[3]), fill ? brush : pen, fill, penwidth);
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "turtle.show")) {
        turtle_visible = 1;
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "turtle.penup")) {
        turtle_pen = 0;
        return (V) { 0 };
    }
    if (eq(name, "turtle.pendown")) {
        turtle_pen = 1;
        return (V) { 0 };
    }
    if (eq(name, "turtle.hide")) {
        turtle_visible = 0;
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "turtle.turn") || eq(name, "turtle.turnleft") || eq(name, "turtle.turnright")) {
        turtle_visible = 1;
        turtle_angle += eq(name, "turtle.turn") ? num(a[0]) : eq(name, "turtle.turnright") ? 90 : - 90;
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "turtle.move")) {
        turtle_visible = 1;
        double d = num(a[0]), r = turtle_angle * 0.017453292519943295;
        double x = turtle_x, y = turtle_y;
        int steps = turtle_speed >= 10 ? 1 : clampi(fabs(d) / fmax(1, turtle_speed), 1, 20000);
        for (int i = 1; i <= steps && !rt_done; i++) {
            double nx = x + sin(r) * d * i / steps, ny = y - cos(r) * d * i / steps;
            if (turtle_pen) raster_line(canvas, turtle_x, turtle_y, nx, ny, pen, penwidth);
            turtle_x = nx;
            turtle_y = ny;
            dirty = 1;
            if (turtle_speed < 10) delay_ms((11 - turtle_speed) * 2);
        }
        return (V) { 0 };
    }
    if (eq(name, "shapes.addrectangle") || eq(name, "shapes.addellipse")) {
        if (nshapes == cshapes) {
            cshapes = cshapes ? cshapes * 2 : 64;
            Shape * p = realloc(shapes,(size_t) cshapes * sizeof(Shape));
            if (!p) fatal("Out of memory");
            shapes = p;
        }
        Shape s = { 0 }; s.opacity=100;
        s.w = num(a[0]);
        s.h = num(a[1]);
        s.zx = s.w;
        s.zy = s.h;
        s.brush = brush;
        s.pen = pen;
        s.penwidth = penwidth;
        s.ellipse = eq(name, "shapes.addellipse");
        shapes[nshapes++] = s;
        dirty = 1;
        return number(nshapes);
    }
    if (eq(name, "shapes.getleft")) {
        Shape * s = shape_by(a[0]);
        return number(s ? s->x : 0);
    }
    if (eq(name, "shapes.gettop")) {
        Shape * s = shape_by(a[0]);
        return number(s ? s->y : 0);
    }
    if (eq(name, "shapes.move")) {
        Shape * s = shape_by(a[0]);
        if (!s) return (V) { 0 };
        s->x = num(a[1]);
        s->y = num(a[2]);
        s->active = 0;
        dirty = 1;
        return (V) { 0 };
    }
    if (eq(name, "shapes.animate")) {
        update_shapes();
        Shape * s = shape_by(a[0]);
        if (!s) return (V) { 0 };
        s->fromx = s->x;
        s->fromy = s->y;
        s->tox = num(a[1]);
        s->toy = num(a[2]);
        s->start = sd.GetTicks();
        s->duration = (U32) clampi(num(a[3]), 0, 2147483000);
        s->active = 1;
        dirty = 1;
        return (V) { 0 };
    }
    fatal("Runtime line %d: unknown operation %s", rt_line, name);
    return (V) { 0 };
}

static void runtime_init(void) {
    slim_console_init();
    slim_clock(& epoch);
    srand((unsigned) time(NULL) ^ (unsigned) getpid());
    setvbuf(stdout, NULL, _IONBF, 0);
}

static void runtime_finish(void) {
    if (gw) {
        last_frame = sd.GetTicks() - 20;
        present();
    }
    while (!rt_done && (gw || (event_handlers[4] && !timer_paused) || slim_sound_active())) {
        pump();
        struct timespec t = { 0, 8000000 };
        slim_sleep(& t, NULL);
    }
}

static void runtime_cleanup(void) {
    slim_key_mode(0);
    slim_media_cleanup();
    slim_vector_cleanup();
    if (console_colored) fputs("\033[0m", stdout);
    temp_floor = 0;
    clear_temp();
    free(temps);
    if (globals) arr_free(globals);
    if (stacks) arr_free(stacks);

    for (int i = 0; i < nshapes; i++) free(shapes[i].text);
    for (int i = 0; i < ncontrols; i++) free(controls[i].text);
    free(controls);
    free(shapes);
    free(canvas);
    free(frame);
    if (gt) sd.DestroyTexture(gt);
    if (gr) sd.DestroyRenderer(gr);
    if (gw) sd.DestroyWindow(gw);
    if (sd.lib) {
        sd.Quit();
        slim_dlclose(sd.lib);
    }
})
