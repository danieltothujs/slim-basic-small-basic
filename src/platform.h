#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <wchar.h>
#include <ctype.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <setjmp.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commdlg.h>
#include <io.h>
#include <direct.h>
#include <process.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifndef PATH_MAX
#define PATH_MAX 32768
#endif
#define strncasecmp _strnicmp
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define W_OK 2
#define X_OK 0
#define F_OK 0
#define isatty _isatty
#define getpid _getpid
#define getcwd slim_getcwd
#define read _read
#define write _write
#define close _close
#define fdopen _fdopen
#define fileno _fileno
#define rmdir _rmdir
#ifndef S_ISDIR
#define S_ISDIR(m) (((m)&_S_IFMT)==_S_IFDIR)
#endif
#else
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/select.h>
#include <dlfcn.h>
#include <dirent.h>
#endif
#define SLIM_PLATFORM(...) __VA_ARGS__ static const char slim_platform_source[] = #__VA_ARGS__;
#ifdef _WIN32
SLIM_PLATFORM(
static wchar_t * slim_wide(const char * s) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, - 1, NULL, 0);
    if (!n) return NULL;
    wchar_t * w = calloc((size_t) n, sizeof(* w));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, - 1, w, n);
    return w;
}

static char *slim_getcwd(char *out, size_t capacity) {
    wchar_t directory[32768];
    DWORD length = GetCurrentDirectoryW(32768, directory);
    if (!length || length >= 32768 || capacity > INT_MAX ||
        !WideCharToMultiByte(CP_UTF8, 0, directory, -1, out, (int)capacity, NULL, NULL)) {
        errno = ERANGE;
        return NULL;
    }
    return out;
}

static int slim_clock(struct timespec * t) {
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(& q);
    QueryPerformanceFrequency(& f);
    t->tv_sec = (time_t)(q.QuadPart / f.QuadPart);
    t->tv_nsec = (long)((q.QuadPart % f.QuadPart) * 1000000000 / f.QuadPart);
    return 0;
}

static int slim_sleep(const struct timespec * t, struct timespec * unused) {
    (void) unused;
    Sleep((DWORD)(t->tv_sec * 1000 + (t->tv_nsec + 999999) / 1000000));
    return 0;
}

static struct tm * slim_localtime(const time_t * t, struct tm * out) {
    struct tm * v = localtime(t);
    if (v) * out = * v;
    return v ? out : NULL;
}

static void * slim_dlopen(const char * s, int flags) {
    (void) flags;
    wchar_t * w = slim_wide(s);
    HMODULE m = w ? LoadLibraryW(w) : NULL;
    free(w);
    return (void *) m;
}

static void * slim_dlsym(void * lib, const char * s) {
    FARPROC p = GetProcAddress((HMODULE) lib, s);
    void * v = NULL;
    memcpy(& v, & p, sizeof(v));
    return v;
}

static void slim_dlclose(void * lib) {
    if (lib != (void *) 1) FreeLibrary((HMODULE) lib);
}

static FILE * slim_fopen(const char * s, const char * mode) {
    wchar_t * w = slim_wide(s), * m = slim_wide(mode);
    FILE * f = w && m ? _wfopen(w, m) : NULL;
    free(w);
    free(m);
    return f;
}

static int slim_replace(const char * a, const char * b) {
    wchar_t * x = slim_wide(a), * y = slim_wide(b);
    int ok = x && y && MoveFileExW(x, y, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    free(x);
    free(y);
    if (!ok) errno = EACCES;
    return ok ? 0 : - 1;
}

static int slim_unlink(const char * s) {
    wchar_t * w = slim_wide(s);
    int r = w ? _wunlink(w) : - 1;
    free(w);
    return r;
}

static int slim_access(const char * s, int mode) {
    wchar_t * w = slim_wide(s);
    int r = w ? _waccess(w, mode) : - 1;
    free(w);
    return r;
}

static int slim_stdin_ready(void) {
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    DWORD n = 0;
    DWORD type = GetFileType(h);
    if (type == FILE_TYPE_DISK) return 1;
    if (type == FILE_TYPE_PIPE) {
        if (!PeekNamedPipe(h, NULL, 0, NULL, & n, NULL)) return 1;
        if (n) return 1;
        Sleep(8);
        return 0;
    }
    if (WaitForSingleObject(h, 8) != WAIT_OBJECT_0) return 0;
    INPUT_RECORD rec;
    if (!PeekConsoleInputW(h, & rec, 1, & n)) return 1;
    if (n && rec.EventType == KEY_EVENT && rec.Event.KeyEvent.bKeyDown && rec.Event.KeyEvent.uChar.UnicodeChar) return 1;
    if (n) ReadConsoleInputW(h, & rec, 1, & n);
    return 0;
}

static void slim_console_init(void) {
    _setmode(STDIN_FILENO, _O_BINARY);
    _setmode(STDOUT_FILENO, _O_BINARY);
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}
)
#else
SLIM_PLATFORM(
static int slim_clock(struct timespec * t) {
    return clock_gettime(CLOCK_MONOTONIC, t);
}

static int slim_sleep(const struct timespec * t, struct timespec * unused) {
    return nanosleep(t, unused);
}

static struct tm * slim_localtime(const time_t * t, struct tm * out) {
    return localtime_r(t, out);
}

static void * slim_dlopen(const char * s, int flags) {
    (void) flags;
    return dlopen(s, RTLD_NOW | RTLD_LOCAL);
}

static void * slim_dlsym(void * lib, const char * s) {
    return dlsym(lib, s);
}

static void slim_dlclose(void * lib) {
    if (lib != (void *) 1) dlclose(lib);
}

static FILE * slim_fopen(const char * s, const char * mode) {
    return fopen(s, mode);
}

static int slim_replace(const char * a, const char * b) {
    return rename(a, b);
}

static int slim_unlink(const char * s) {
    return unlink(s);
}

static int slim_access(const char * s, int mode) {
    return access(s, mode);
}

static int slim_stdin_ready(void) {
    fd_set set;
    FD_ZERO(& set);
    FD_SET(STDIN_FILENO, & set);
    struct timeval tv = { 0, 8000 };
    return select(STDIN_FILENO + 1, & set, NULL, NULL, & tv);

}

static void slim_console_init(void) {
    /* POSIX terminals and pipes already carry UTF-8 bytes unchanged. */
}
)
#endif
/* Process supervision does not depend on SDL initialization. */
static uint32_t slim_ticks(void) {
    struct timespec value;
    slim_clock(& value);
    return (uint32_t)((uint64_t) value.tv_sec * 1000 + value.tv_nsec / 1000000);
}
