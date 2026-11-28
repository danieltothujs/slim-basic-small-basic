/* Native process services, temporary files and standalone program packaging. */
#ifdef _WIN32
typedef struct {
    HANDLE process, job;
    DWORD id;
} SlimProcess;
static int slim_quote_args(char * out, size_t cap, char * const * args) {
    size_t n = 0;
    for (int k = 0; args[k]; k++) {
        if (k) {
            if (n + 1 >= cap) return 0;
            out[n++] = ' ';
        }
        if (n + 1 >= cap) return 0;
        out[n++] = '"';
        const char * p = args[k];
        while (* p) {
            size_t slashes = 0;
            while (* p == '\\') {
                slashes++;
                p++;
            }
            size_t count = (* p == '"' || !* p) ? slashes * 2 : slashes;
            while (count--) {
                if (n + 1 >= cap) return 0;
                out[n++] = '\\';
            }
            if (!* p) break;
            if (* p == '"') {
                if (n + 1 >= cap) return 0;
                out[n++] = '\\';
            }
            if (n + 1 >= cap) return 0;
            out[n++] = * p++;
        }
        if (n + 1 >= cap) return 0;
        out[n++] = '"';
    }
    out[n] = 0;
    return 1;
}

static int slim_spawn(char * const * args, HANDLE in, HANDLE out, SlimProcess * child, int grouped) {
    char command[65536];
    if (!slim_quote_args(command, sizeof(command), args)) return 0;
    wchar_t * wide = slim_wide(command);
    if (!wide) return 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(& si, sizeof(si));
    ZeroMemory(& pi, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in;
    si.hStdOutput = si.hStdError = out;
    HANDLE job = NULL;
    if (grouped) {
        job = CreateJobObjectW(NULL, NULL);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit;
        ZeroMemory(& limit, sizeof(limit));
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, & limit, sizeof(limit))) {
            if (job) CloseHandle(job);
            free(wide);
            return 0;
        }
    }
    BOOL ok = CreateProcessW(NULL, wide, NULL, NULL, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW, NULL, NULL, & si, & pi);
    free(wide);
    if (!ok) {
        if (job) CloseHandle(job);
        return 0;
    }
    if (job && !AssignProcessToJobObject(job, pi.hProcess)) {
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(job);
        return 0;
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    * child = (SlimProcess) { pi.hProcess, job, pi.dwProcessId };
    return 1;
}

static int slim_wait_process(SlimProcess * p) {
    WaitForSingleObject(p->process, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(p->process, & code);
    CloseHandle(p->process);
    if (p->job) CloseHandle(p->job);
    memset(p, 0, sizeof(* p));
    return (int) code;
}

static int tool_run(char * const * args, const char * capture) {
    _putenv_s("LC_ALL", "C");
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (capture) {
        wchar_t * w = slim_wide(capture);
        SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
        out = w ? CreateFileW(w, GENERIC_WRITE, FILE_SHARE_READ, & sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL) : INVALID_HANDLE_VALUE;
        free(w);
        if (out == INVALID_HANDLE_VALUE) return 1;
    }
    SlimProcess child;
    int ok = slim_spawn(args, GetStdHandle(STD_INPUT_HANDLE), out, & child, 0);
    int rc = ok ? slim_wait_process(& child) : 127;
    if (capture) CloseHandle(out);
    if (!ok) fprintf(stderr, "Cannot start: %s (Win32: %lu)\n", args[0],(unsigned long) GetLastError());
    return rc;
}

static int temp_directory(char * out, size_t cap, const char * prefix) {
    wchar_t temp[32768];
    if (!GetTempPathW(32768, temp)) return 0;
    char base[32768];
    if (!WideCharToMultiByte(CP_UTF8, 0, temp, - 1, base, sizeof(base), NULL, NULL)) return 0;
    for (int i = 0; i < 100; i++) {
        int n = snprintf(out, cap, "%s%s-%lu-%lu-%d", base, prefix,(unsigned long) GetCurrentProcessId(),(unsigned long) GetTickCount(), i);
        if (n < 0 || (size_t) n >= cap) return 0;
        wchar_t * w = slim_wide(out);
        int ok = w && CreateDirectoryW(w, NULL);
        free(w);
        if (ok) return 1;
    }
    return 0;
}

static void remove_temp_tree(const char * path) {
    char pattern[PATH_MAX];
    if (snprintf(pattern, sizeof(pattern), "%s/*", path) >= (int) sizeof(pattern)) return;
    wchar_t * w = slim_wide(pattern);
    WIN32_FIND_DATAW data;
    HANDLE h = w ? FindFirstFileW(w, & data) : INVALID_HANDLE_VALUE;
    free(w);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L"..")) continue;
            char name[PATH_MAX], full[PATH_MAX];
            if (!WideCharToMultiByte(CP_UTF8, 0, data.cFileName, - 1, name, sizeof(name), NULL, NULL)) continue;
            if (snprintf(full, sizeof(full), "%s/%s", path, name) >= (int) sizeof(full)) continue;
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) remove_temp_tree(full);
            else slim_unlink(full);
        }
        while (FindNextFileW(h, & data));
        FindClose(h);
    }
    w = slim_wide(path);
    if (w) RemoveDirectoryW(w);
    free(w);
}

static int slim_mkstemp(char * name) {
    char * slot = strstr(name, ".tmpXXXXXX");
    if (slot) slot += 4;
    else slot = strstr(name, "XXXXXX");
    if (!slot) return - 1;
    for (int i = 0; i < 100; i++) {
        unsigned long key = (unsigned long) GetTickCount() ^ (unsigned long) GetCurrentProcessId() ^ (unsigned long)(i * 7919);
        char hex[7];
        snprintf(hex, sizeof(hex), "%06lx", key & 0xffffff);
        memcpy(slot, hex, 6);
        wchar_t * w = slim_wide(name);
        HANDLE h = w ? CreateFileW(w, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL) : INVALID_HANDLE_VALUE;
        free(w);
        if (h != INVALID_HANDLE_VALUE) return _open_osfhandle((intptr_t) h, _O_BINARY | _O_WRONLY);
    }
    errno = EEXIST;
    return - 1;
}

#define SLIM_EXE ".exe"
#else
static int status_code(int status) {
    return WIFEXITED(status) ? WEXITSTATUS(status) : WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1;
}

static int waitchild(pid_t pid) {
    int s;
    while (waitpid(pid, & s, 0) < 0) {
        if (errno != EINTR) return 1;
    }
    return status_code(s);
}

static int tool_run(char * const * args, const char * capture) {
    fflush(NULL);
    pid_t pid = fork();
    if (!pid) {
        setenv("LC_ALL", "C", 1);
        if (capture) {
            int fd = open(capture, O_WRONLY | O_CREAT | O_TRUNC, 0600);
            if (fd < 0) _exit(126);
            dup2(fd, 1);
            close(fd);
        }
        execvp(args[0], args);
        perror(args[0]);
        _exit(127);
    }
    if (pid < 0) return 1;
    return waitchild(pid);
}

static int temp_directory(char * out, size_t cap, const char * prefix) {
    const char * base = getenv("TMPDIR");
    if (!base || !* base || slim_access(base, W_OK | X_OK)) base = "/tmp";
    if (slim_access(base, W_OK | X_OK)) base = ".";
    int n = snprintf(out, cap, "%s/%s-XXXXXX", base, prefix);
    if (n < 0 || (size_t) n >= cap) {
        errno = ENAMETOOLONG;
        return 0;
    }
    return mkdtemp(out) != NULL;
}

static void remove_temp_tree(const char * path) {
    DIR * d = opendir(path);
    if (!d) return;
    struct dirent * e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        size_t n = strlen(path) + strlen(e->d_name) + 2;
        char * p = mem(n);
        snprintf(p, n, "%s/%s", path, e->d_name);
        struct stat st;
        if (!lstat(p, & st)) {
            if (S_ISDIR(st.st_mode)) remove_temp_tree(p);
            else slim_unlink(p);
        }
        free(p);
    }
    closedir(d);
    rmdir(path);
}

static int slim_mkstemp(char * name) {
    return mkstemp(name);
}

#define SLIM_EXE ""
#endif
#ifndef _WIN32
/* A static launcher carries the generated ELF, SDL and its linked dependency
 * closure in an appended archive. It extracts into a private directory, runs
 * the bundled ELF loader, forwards termination signals and removes the files.
 * No compiler, BASIC source, SDL installation or static ALSA is needed there.
 * Desktop services and graphics drivers still belong to the target system. */
#define SLIM_LAUNCHER(...) static const char slim_launcher_source[] = #__VA_ARGS__;
SLIM_LAUNCHER(
typedef struct {
    char name[256];
    uint64_t offset, size;
} BundleEntry;
typedef struct {
    char magic[16];
    uint64_t table, count, loader;
} BundleFooter;
static volatile sig_atomic_t child_pid;
static void forward_signal(int sig) {
    if (child_pid > 0) kill((pid_t) child_pid, sig);
}

static void clean_bundle(const char * directory, BundleEntry * entries, size_t count) {
    char path[8192];
    for (size_t i = 0; i < count; i++) {
        if (!memchr(entries[i].name, 0, sizeof(entries[i].name)) || strchr(entries[i].name, '/') || !strcmp(entries[i].name, ".") || !strcmp(entries[i].name, "..")) continue;
        snprintf(path, sizeof(path), "%s/%s", directory, entries[i].name);
        unlink(path);
    }
    rmdir(directory);
}

int main(int argc, char * * argv) {
    FILE * self = fopen("/proc/self/exe", "rb");
    BundleFooter footer;
    BundleEntry * entries = NULL;
    char directory[8192], path[8192], loader[8192], application[8192];
    int rc = 1;
    const char * base = getenv("TMPDIR");
    if (!base || !* base || access(base, W_OK | X_OK)) base = "/tmp";
    if (access(base, W_OK | X_OK)) base = ".";
    if (snprintf(directory, sizeof(directory), "%s/slim-app-XXXXXX", base) >= (int) sizeof(directory)) return 1;
    if (!self || fseeko(self, - (off_t) sizeof(footer), SEEK_END) || fread(& footer, sizeof(footer), 1, self) != 1 || memcmp(footer.magic, "SLIM_BUNDLE_V1", 14) || footer.count < 2 || footer.count > 512 || footer.loader >= footer.count) {
        fputs("Slim Basic: invalid embedded application archive.\n", stderr);
        if (self) fclose(self);
        return 1;
    }
    entries = calloc((size_t) footer.count, sizeof(* entries));
    if (!entries) {
        fclose(self);
        return 1;
    }
    if (fseeko(self,(off_t) footer.table, SEEK_SET) || fread(entries, sizeof(* entries),(size_t) footer.count, self) != footer.count) {
        free(entries);
        fclose(self);
        return 1;
    }
    if (!mkdtemp(directory)) {
        perror("Slim Basic temporary directory");
        free(entries);
        fclose(self);
        return 1;
    }
    for (size_t i = 0; i < (size_t) footer.count; i++) {
        BundleEntry * e = entries + i;
        if (!memchr(e->name, 0, sizeof(e->name)) || strchr(e->name, '/') || !strcmp(e->name, ".") || !strcmp(e->name, "..")) goto finish;
        if (snprintf(path, sizeof(path), "%s/%s", directory, e->name) >= (int) sizeof(path)) goto finish;
        int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0700);
        if (fd < 0) {
            perror(path);
            goto finish;
        }
        int ok = 1;
        if (fseeko(self,(off_t) e->offset, SEEK_SET)) ok = 0;
        uint64_t left = e->size;
        char buffer[65536];
        while (ok && left) {
            size_t n = left > sizeof(buffer) ? sizeof(buffer) :(size_t) left;
            if (fread(buffer, 1, n, self) != n) {
                ok = 0;
                break;
            }
            size_t at = 0;
            while (at < n) {
                ssize_t written = write(fd, buffer + at, n - at);
                if (written < 0 && errno == EINTR) continue;
                if (written <= 0) {
                    ok = 0;
                    break;
                }
                at += (size_t) written;
            }
            left -= n;
        }
        if (close(fd)) ok = 0;
        if (!ok) goto finish;
    }
    snprintf(loader, sizeof(loader), "%s/%s", directory, entries[footer.loader].name);
    snprintf(application, sizeof(application), "%s/%s", directory, entries[0].name);
    char * * args = calloc((size_t) argc + 5, sizeof(char *));
    if (!args) goto finish;
    args[0] = loader;
    args[1] = "--library-path";
    args[2] = directory;
    args[3] = application;
    for (int i = 1; i < argc; i++) args[i + 3] = argv[i];
    signal(SIGINT, forward_signal);
    signal(SIGTERM, forward_signal);
    signal(SIGHUP, forward_signal);
    pid_t pid = fork();
    if (!pid) {
        signal(SIGINT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        signal(SIGHUP, SIG_DFL);
        setenv("LD_LIBRARY_PATH", directory, 1);
        execv(loader, args);
        perror("Slim Basic embedded loader");
        _exit(127);
    }
    free(args);
    if (pid < 0) {
        perror("fork");
        goto finish;
    }
    child_pid = pid;
    int status;
    while (waitpid(pid, & status, 0) < 0) {
        if (errno != EINTR) goto finish;
    }
    child_pid = 0;
    rc = WIFEXITED(status) ? WEXITSTATUS(status) : WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1;
    finish : fclose(self);
    clean_bundle(directory, entries,(size_t) footer.count);
    free(entries);
    return rc;
}) typedef struct {
    char name[256], path[PATH_MAX];
    uint64_t offset, size;
} BundleFile;
static int bundle_add(BundleFile * files, int * count, const char * name, const char * path) {
    if (!* name || strchr(name, '/') || strlen(name) >= sizeof(files[0].name) || strlen(path) >= sizeof(files[0].path)) return 0;
    for (int i = 0; i < * count; i++) if (!strcmp(files[i].name, name)) return 1;
    if (* count >= 512) return 0;
    struct stat st;
    if (stat(path, & st) || !S_ISREG(st.st_mode)) return 0;
    BundleFile * e = files + (* count)++;
    strcpy(e->name, name);
    strcpy(e->path, path);
    e->size = (uint64_t) st.st_size;
    return 1;
}

static int bundle_dependencies(BundleFile * files, int * count, const char * binary, const char * capture, int * loader) {
    char * args[] = { "ldd",(char *) binary, NULL };
    if (tool_run(args, capture)) return 0;
    char * listing = readfile(capture);
    if (!listing) return 0;
    int ok = 1;
    char * state = NULL;
    for (char * line = strtok_r(listing, "\n", & state); line; line = strtok_r(NULL, "\n", & state)) {
        while (isspace((unsigned char) * line)) line++;
        char name[256], path[PATH_MAX];
        char * arrow = strstr(line, "=>");
        if (arrow) {
            if (sscanf(line, "%255s", name) != 1) continue;
            char * start = arrow + 2;
            while (isspace((unsigned char) * start)) start++;
            if (!strncmp(start, "not found", 9)) {
                fprintf(stderr, "Missing runtime dependency: %s\n", name);
                ok = 0;
                continue;
            }
            char * end = strstr(start, " (");
            if (!end) end = start + strlen(start);
            while (end > start && isspace((unsigned char) end[- 1])) end--;
            size_t n = (size_t)(end - start);
            if (n >= sizeof(path)) {
                ok = 0;
                continue;
            }
            memcpy(path, start, n);
            path[n] = 0;
        } else if (* line == '/') {
            char * end = strstr(line, " (");
            if (!end) end = line + strlen(line);
            size_t n = (size_t)(end - line);
            if (n >= sizeof(path)) {
                ok = 0;
                continue;
            }
            memcpy(path, line, n);
            path[n] = 0;
            const char * base = strrchr(path, '/');
            const char * filename = base ? base + 1 : path;
            if (strlen(filename) >= sizeof(name)) {
                ok = 0;
                continue;
            }
            strcpy(name, filename);
        } else continue;
        if (!bundle_add(files, count, name, path)) {
            ok = 0;
            continue;
        }
        if (strstr(name, "ld-linux") || strstr(name, "ld-musl")) {
            for (int i = 0; i < * count; i++) if (!strcmp(files[i].name, name)) * loader = i;
        }
    }
    free(listing);
    return ok;
}

static int bundle_optional(BundleFile * files, int * count, const char * name, const char * symbol, const char * capture, int * loader) {
    void * lib = slim_dlopen(name, 0);
    if (!lib) return 1;
    void * address = slim_dlsym(lib, symbol);
    Dl_info info;
    int ok = address && dladdr(address, & info) && info.dli_fname && bundle_add(files, count, name, info.dli_fname) && bundle_dependencies(files, count, info.dli_fname, capture, loader);
    slim_dlclose(lib);
    return ok;
}

static int compile_source(const char * text, const char * output, const char * emit_only, int standalone);
static int bundle_graphics(const char * text, const char * output) {
    char directory[PATH_MAX];
    if (!temp_directory(directory, sizeof(directory), "slim-bundle")) return 1;
    char app[PATH_MAX + 32], launcher[PATH_MAX + 32], capture[PATH_MAX + 32];
    snprintf(app, sizeof(app), "%s/application", directory);
    snprintf(launcher, sizeof(launcher), "%s/launcher.c", directory);
    snprintf(capture, sizeof(capture), "%s/dependencies", directory);
    int rc = compile_source(text, app, NULL, 0);
    BundleFile * files = mem(512 * sizeof(* files));
    int count = 0, loader = - 1;
    if (!rc && !bundle_add(files, & count, "application", app)) rc = 1;
    if (!rc && !sdl_load()) {
        fputs("Graphics export requires the SDL2 runtime installed on the build machine.\n", stderr);
        rc = 1;
    }
    if (!rc) {
        void * symbol = NULL;
        memcpy(& symbol, & sd.Init, sizeof(symbol));
        Dl_info info;
        if (!dladdr(symbol, & info) || !info.dli_fname) {
            fputs("Cannot locate the SDL2 runtime for packaging.\n", stderr);
            rc = 1;
        } else {
            if (!bundle_add(files, & count, "libSDL2-2.0.so.0", info.dli_fname) || !bundle_dependencies(files, & count, info.dli_fname, capture, & loader)) rc = 1;
        }
    }
    if (!rc && !bundle_optional(files, & count, "libudev.so.1", "udev_new", capture, & loader)) rc = 1;
    if (!rc && !bundle_optional(files, & count, "libpangocairo-1.0.so.0", "pango_cairo_create_layout", capture, & loader)) rc = 1;
    if (!rc && !bundle_optional(files, &count, "libcairo.so.2", "cairo_image_surface_create_from_png_stream", capture, &loader)) rc = 1;
    if (!rc && !bundle_optional(files, &count, "libcurl.so.4", "curl_easy_init", capture, &loader)) rc = 1;
    if (!rc && !bundle_optional(files, &count, "libSDL2_image-2.0.so.0", "IMG_Load_RW", capture, &loader)) rc = 1;
    if (!rc && !bundle_dependencies(files, & count, app, capture, & loader)) rc = 1;
    if (loader < 0) {
        fputs("Cannot locate a compatible ELF runtime loader.\n", stderr);
        rc = 1;
    }
    FILE * source = NULL;
    if (!rc) {
        source = slim_fopen(launcher, "wb");
        if (!source) rc = 1;
        else {
            fputs("#define _POSIX_C_SOURCE 200809L\n#include <stdio.h>\n#include <stdlib.h>\n#include <stdint.h>\n#include <string.h>\n#include <unistd.h>\n#include <fcntl.h>\n#include <sys/types.h>\n#include <sys/wait.h>\n#include <signal.h>\n#include <errno.h>\n", source);
            fputs(slim_launcher_source, source);
            if (fclose(source)) rc = 1;
        }
    }
    size_t cap = strlen(output) + 32;
    char * temporary = mem(cap);
    snprintf(temporary, cap, "%s.tmpXXXXXX", output);
    int fd = slim_mkstemp(temporary);
    if (fd < 0) rc = 1;
    else close(fd);
    if (!rc) {
        const char * cc = getenv("SLIM_CC");
        char * args[] = {
            (char *)(cc && * cc ? cc : "gcc"), "-std=c11", "-O2", "-static", launcher, "-o", temporary, NULL
        };
        rc = tool_run(args, NULL);
    }
    if (!rc) {
        FILE * target = slim_fopen(temporary, "ab");
        if (!target) rc = 1;
        else {
            for (int i = 0; i < count && !rc; i++) {
                BundleFile * e = files + i;
                off_t offset = ftello(target);
                if (offset < 0) {
                    rc = 1;
                    break;
                }
                e->offset = (uint64_t) offset;
                FILE * input = slim_fopen(e->path, "rb");
                if (!input) {
                    rc = 1;
                    break;
                }
                char buffer[65536];
                size_t n;
                uint64_t copied = 0;
                while ((n = fread(buffer, 1, sizeof(buffer), input)) > 0) {
                    if (fwrite(buffer, 1, n, target) != n) {
                        rc = 1;
                        break;
                    }
                    copied += n;
                }
                if (ferror(input) || copied != e->size) rc = 1;
                fclose(input);
            }
            typedef struct {
                char name[256];
                uint64_t offset, size;
            } DiskEntry;
            typedef struct {
                char magic[16];
                uint64_t table, count, loader;
            } DiskFooter;
            DiskFooter footer = {
                { 0 },
                0,(uint64_t) count,(uint64_t) loader
            };
            memcpy(footer.magic, "SLIM_BUNDLE_V1", 14);
            off_t table = ftello(target);
            if (table < 0) rc = 1;
            footer.table = (uint64_t) table;
            for (int i = 0; i < count && !rc; i++) {
                DiskEntry e = {
                    { 0 },
                    files[i].offset, files[i].size
                };
                strcpy(e.name, files[i].name);
                if (fwrite(& e, sizeof(e), 1, target) != 1) rc = 1;
            }
            if (!rc && fwrite(& footer, sizeof(footer), 1, target) != 1) rc = 1;
            if (fclose(target)) rc = 1;
        }
    }
    if (!rc && (chmod(temporary, 0755) || slim_replace(temporary, output))) rc = 1;
    if (!rc) fprintf(stderr, "Exported one standalone ELF with SDL2 and %d bundled runtime files.\n", count);
    else fputs("Graphics export failed. The previous output file was preserved.\n", stderr);
    slim_unlink(temporary);
    remove_temp_tree(directory);
    free(temporary);
    free(files);
    return rc;
}

#endif
/* sdl2-config is trusted toolchain metadata, parsed as argv, never shell code. */
static int split_flags(char * text, char * * argv, int * argc, int cap) {
    char * r = text, * w = text;
    while (* r) {
        while (isspace((unsigned char) * r)) r++;
        if (!* r) break;
        if (* argc >= cap - 1) return 0;
        argv[(* argc)++] = w;
        int quote = 0;
        while (* r) {
            char c = * r++;
            if (!quote && isspace((unsigned char) c)) break;
            if (c == '\\' && quote != '\'' && * r) {
                * w++ = * r++;
                continue;
            }
            if (c == '\'' || c == '"') {
                if (!quote) {
                    quote = c;
                    continue;
                }
                if (quote == c) {
                    quote = 0;
                    continue;
                }
            }
            * w++ = c;
        }
        if (quote) return 0;
        * w++ = 0;
    }
    argv[* argc] = NULL;
    return 1;
}

static int needs_graphics(Parser * p) {
    for (size_t i = 0; i < p->nt; i++) if (p->t[i].kind == T_ID && (eq(p->t[i].s, "GraphicsWindow") || eq(p->t[i].s, "Turtle") || eq(p->t[i].s, "Shapes") || eq(p->t[i].s, "Controls") || eq(p->t[i].s, "Mouse") || eq(p->t[i].s, "Desktop") || eq(p->t[i].s, "Sound") || eq(p->t[i].s, "ImageList"))) return 1;
    return 0;
}

static int compile_source(const char * text, const char * output, const char * emit_only, int standalone) {
    Parser p;
    if (!parse_source(& p, text)) {
        fprintf(stderr, "Slim Basic %s\n", p.error);
        parser_free(& p);
        return 1;
    }
    if (emit_only) {
        FILE * f = slim_fopen(emit_only, "wb");
        if (!f) {
            perror(emit_only);
            parser_free(& p);
            return 1;
        }
        int ok = generate(f, & p, 0);
        if (fclose(f)) ok = 0;
        parser_free(& p);
        return !ok;
    }
#ifndef _WIN32
    if (standalone && needs_graphics(& p)) {
        parser_free(& p);
        return bundle_graphics(text, output);
    }
#endif
    int graphics_export = standalone && needs_graphics(& p);
    char dir[PATH_MAX];
    if (!temp_directory(dir, sizeof(dir), "slim-compile")) {
        perror("Temporary directory");
        parser_free(& p);
        return 1;
    }
    char src[PATH_MAX + 32], config[PATH_MAX + 32];
    snprintf(src, sizeof(src), "%s/program.c", dir);
    snprintf(config, sizeof(config), "%s/flags", dir);
    FILE * f = slim_fopen(src, "wb");
    if (!f) {
        perror(src);
        remove_temp_tree(dir);
        parser_free(& p);
        return 1;
    }
    int ok = generate(f, & p, standalone);
    if (fclose(f)) ok = 0;
    parser_free(& p);
    char * flags = NULL;
    char * args[256];
    int count = 0;
    const char * cc = getenv("SLIM_CC");
    if (!cc || !* cc) cc = "gcc";
    args[count++] = (char *) cc;
    args[count++] = "-std=c11";
    args[count++] = "-O2";
    if (standalone) args[count++] = "-static";
    args[count++] = src;
    args[count++] = "-o";
    size_t n = strlen(output) + 32;
    char * tmp = mem(n);
    snprintf(tmp, n, "%s.tmpXXXXXX" SLIM_EXE, output);
    int fd = slim_mkstemp(tmp);
    if (fd < 0) {
        perror(tmp);
        ok = 0;
    } else close(fd);
    args[count++] = tmp;
    if (graphics_export) {
        char * cfg[] = {
#ifdef _WIN32
        "pkg-config", "--static", "--libs", "sdl2", NULL
#else
        "sdl2-config", "--static-libs", NULL
#endif
        };
        if (tool_run(cfg, config)) {
            fputs("Windows graphics export requires the MinGW SDL2 static development package, its dependencies and pkg-config.\n", stderr);
            ok = 0;
        } else {
            flags = readfile(config);
            if (!flags || !* flags || !split_flags(flags, args, & count, 245)) {
                fputs("Invalid SDL2 compiler flags.\n", stderr);
                ok = 0;
            }
        }
    }
    args[count++] = "-lm";
#ifndef _WIN32
    args[count++] = "-ldl";
#endif
    args[count] = NULL;
    int rc = ok ? tool_run(args, NULL) : 1;
    if (!rc) {
#ifndef _WIN32
        if (chmod(tmp, 0755)) {
            perror(tmp);
            rc = 1;
        }
#endif
        if (!rc && slim_replace(tmp, output)) {
            perror(output);
            rc = 1;
        }
    }
    if (rc && standalone) fputs("Standalone export failed. Check the compiler and static libraries. The previous output file was preserved.\n", stderr);
    slim_unlink(tmp);
    remove_temp_tree(dir);
    free(tmp);
    free(flags);
    return rc;
}
