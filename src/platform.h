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
#include <termios.h>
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
    slim_utf8_argv = calloc((size_t)(count + 1),sizeof(char *));
    if(!slim_utf8_argv)abort();
    slim_utf8_argc = count;
    for (int i = 0; i < count; i++) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wide[i], - 1, NULL, 0, NULL, NULL);
        slim_utf8_argv[i] = calloc((size_t)n,1);
        if(!slim_utf8_argv[i])abort();
        WideCharToMultiByte(CP_UTF8, 0, wide[i], - 1, slim_utf8_argv[i], n, NULL, NULL);
    }
    LocalFree(wide);
    FreeLibrary(shell);
    * argc = count;
    * argv = slim_utf8_argv;
    atexit(free_main_args);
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

static int slim_path_kind(const char *path) {
    wchar_t *w=slim_wide(path); DWORD a=w?GetFileAttributesW(w):INVALID_FILE_ATTRIBUTES; free(w);
    return a==INVALID_FILE_ATTRIBUTES?0:(a&FILE_ATTRIBUTE_DIRECTORY)?2:1;
}
static int slim_make_dir(const char *path) { wchar_t *w=slim_wide(path); int r=w?_wmkdir(w):-1;free(w);return r; }
static int slim_remove_dir(const char *path) { wchar_t *w=slim_wide(path);int r=w?_wrmdir(w):-1;free(w);return r; }
static char **slim_list_dir(const char *path, int *count) {
    *count=-1;size_t length=strlen(path);char *pattern=malloc(length+3);if(!pattern)return NULL;
    snprintf(pattern,length+3,"%s/*",path);wchar_t *w=slim_wide(pattern);free(pattern);
    WIN32_FIND_DATAW data;HANDLE h=w?FindFirstFileW(w,&data):INVALID_HANDLE_VALUE;free(w);
    if(h==INVALID_HANDLE_VALUE) {if(slim_path_kind(path)==2)*count=0;return NULL;}
    char **list=NULL;int n=0;
    do { if(!wcscmp(data.cFileName,L".") || !wcscmp(data.cFileName,L".."))continue;
        int bytes=WideCharToMultiByte(CP_UTF8,0,data.cFileName,-1,NULL,0,NULL,NULL);char *name=malloc(bytes);
        char **next=realloc(list,(size_t)(n+1)*sizeof(*list));if(!name || !next)abort();list=next;
        WideCharToMultiByte(CP_UTF8,0,data.cFileName,-1,name,bytes,NULL,NULL);list[n++]=name;
    }while(FindNextFileW(h,&data));FindClose(h);*count=n;return list;
}
static int slim_remove_link(const char *path){return slim_path_kind(path)==2?slim_remove_dir(path):slim_unlink(path);}
static int slim_is_link(const char *path) {wchar_t *w=slim_wide(path);DWORD a=w?GetFileAttributesW(w):0;free(w);return a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_REPARSE_POINT)!=0;}
static int slim_set_wallpaper(const char *path){wchar_t *w=slim_wide(path);int ok=w && SystemParametersInfoW(SPI_SETDESKWALLPAPER,0,w,SPIF_UPDATEINIFILE|SPIF_SENDCHANGE);free(w);return ok;}
static DWORD slim_key_saved;static int slim_key_active;
static void slim_key_mode(int begin){HANDLE h=GetStdHandle(STD_INPUT_HANDLE);if(begin && !slim_key_active && GetConsoleMode(h,&slim_key_saved)){slim_key_active=SetConsoleMode(h,slim_key_saved & ~(ENABLE_LINE_INPUT|ENABLE_ECHO_INPUT))!=0;}else if(!begin && slim_key_active){SetConsoleMode(h,slim_key_saved);slim_key_active=0;}}
static void slim_console_window(int show) {HWND h=GetConsoleWindow();if(h)ShowWindow(h,show?SW_SHOW:SW_HIDE);}
static void slim_console_title(const char *title) {wchar_t *w=slim_wide(title);if(w){SetConsoleTitleW(w);free(w);}}
static void slim_console_position(int x,int y) {HWND h=GetConsoleWindow();if(h)SetWindowPos(h,NULL,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER);}
static int slim_temp_file(char *path,size_t cap) {wchar_t base[32768],file[32768];if(!GetTempPathW(32768,base)||!GetTempFileNameW(base,L"sba",0,file))return 0;return WideCharToMultiByte(CP_UTF8,0,file,-1,path,(int)cap,NULL,NULL)>0;}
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

static int slim_path_kind(const char *path) {struct stat st;if(stat(path,&st))return 0;return S_ISDIR(st.st_mode)?2:1;}
static int slim_make_dir(const char *path) {return mkdir(path,0777);}
static int slim_remove_dir(const char *path) {return rmdir(path);}
static int slim_remove_link(const char *path){return slim_unlink(path);}
static int slim_is_link(const char *path) {struct stat st;return !lstat(path,&st)&&S_ISLNK(st.st_mode);}
static char **slim_list_dir(const char *path,int *count) {
    *count=-1;DIR *dir=opendir(path);if(!dir)return NULL;char **list=NULL;int n=0;struct dirent *e;
    errno=0;
    while((e=readdir(dir))) {if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
        char **next=realloc(list,(size_t)(n+1)*sizeof(*list));if(!next)abort();list=next;
        size_t len=strlen(e->d_name)+1;list[n]=malloc(len);if(!list[n])abort();memcpy(list[n++],e->d_name,len);
    }
    int error=errno;closedir(dir);if(error){for(int i=0;i<n;i++)free(list[i]);free(list);return NULL;}*count=n;return list;
}
static int slim_set_wallpaper(const char *path){
    const char *desktop=getenv("XDG_CURRENT_DESKTOP");if(!desktop || (!strstr(desktop,"GNOME")&&!strstr(desktop,"gnome")&&!strstr(desktop,"Cinnamon")))return 0;
    char absolute[PATH_MAX];if(!realpath(path,absolute) || access(absolute,R_OK))return 0;size_t n=strlen(absolute);char *uri=malloc(3*n+10);if(!uri)return 0;strcpy(uri,"'file://");char *out=uri+8;
    const char *hex="0123456789ABCDEF";for(const unsigned char *p=(const unsigned char*)absolute;*p;p++){if(isalnum(*p)||strchr("/-._~",*p))*out++=(char)*p;else{*out++='%';*out++=hex[*p>>4];*out++=hex[*p&15];}}*out++='\'';*out=0;
    pid_t child=fork();if(child==0){const char *schema=strstr(desktop,"Cinnamon")?"org.cinnamon.desktop.background":"org.gnome.desktop.background";execlp("gsettings","gsettings","set",schema,"picture-uri",uri,(char*)NULL);_exit(127);}free(uri);if(child<0)return 0;int status;while(waitpid(child,&status,0)<0){if(errno!=EINTR)return 0;}return WIFEXITED(status)&&WEXITSTATUS(status)==0;
}
static struct termios slim_key_saved;static int slim_key_active;
static void slim_key_mode(int begin){if(begin && !slim_key_active && !tcgetattr(STDIN_FILENO,&slim_key_saved)){struct termios mode=slim_key_saved;mode.c_lflag &= (tcflag_t)~(ICANON|ECHO);mode.c_cc[VMIN]=1;mode.c_cc[VTIME]=0;slim_key_active=tcsetattr(STDIN_FILENO,TCSANOW,&mode)==0;}else if(!begin && slim_key_active){tcsetattr(STDIN_FILENO,TCSANOW,&slim_key_saved);slim_key_active=0;}}
static void slim_console_window(int show) {(void)show;}
static void slim_console_title(const char *title) {if(isatty(STDOUT_FILENO)){fputs("\033]0;",stdout);for(const unsigned char *p=(const unsigned char*)title;*p;p++)if(*p>=32 && *p!=127)fputc(*p,stdout);fputs("\007",stdout);}}
static void slim_console_position(int x,int y) {(void)x;(void)y;}
static int slim_temp_file(char *path,size_t cap) {const char *tmp=getenv("TMPDIR");if(!tmp || !*tmp)tmp="/tmp";if(snprintf(path,cap,"%s/slimbasic-XXXXXX",tmp)>=(int)cap)return 0;int fd=mkstemp(path);if(fd<0)return 0;close(fd);return 1;}
)
#endif
/* Process supervision does not depend on SDL initialization. */
static uint32_t slim_ticks(void) {
    struct timespec value;
    slim_clock(& value);
    return (uint32_t)((uint64_t) value.tv_sec * 1000 + value.tv_nsec / 1000000);
}
