/* External run sessions. Author: Tóth Dániel <tothd@ujs.sk>.
 * The terminal owns program stdin/stdout. HTTP never transports console I/O.
 */
typedef struct TerminalSession {
    struct TerminalSession *next;
    char directory[PATH_MAX], status_file[PATH_MAX + 32];
    int finished, stopping, exit_code;
    unsigned long worker;
    U32 stop_time;
#ifdef _WIN32
    SlimProcess process;
#else
    pid_t process;
#endif
} TerminalSession;
static TerminalSession *terminal_sessions;

static int terminal_running(void) {
    for (TerminalSession *s = terminal_sessions; s; s = s->next)
        if (!s->finished) return 1;
    return 0;
}

static void terminal_write_status(const char *path, const char *state, int code) {
    FILE *file = slim_fopen(path, "wb");
    if (file) { fprintf(file, "%s %lu %d\n", state, (unsigned long)getpid(), code); fclose(file); }
}

#ifndef _WIN32
static volatile sig_atomic_t terminal_cancelled;
static void terminal_worker_signal(int number) {
    terminal_cancelled = 1;
    signal(number, SIG_IGN);
    /* Compiler and generated program inherit this private process group. */
    kill(-getpid(), number);
}
#endif

static int terminal_execute(const char *binary) {
#ifdef _WIN32
    char *arguments[] = {(char *)binary, NULL};
    char command[65536];
    if (!slim_quote_args(command, sizeof(command), arguments)) return 127;
    wchar_t *wide = slim_wide(command);
    if (!wide) return 127;
    STARTUPINFOW start; PROCESS_INFORMATION process;
    ZeroMemory(&start, sizeof(start)); ZeroMemory(&process, sizeof(process));
    start.cb = sizeof(start); start.dwFlags = STARTF_USESTDHANDLES;
    start.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    start.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    start.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    BOOL ok = CreateProcessW(NULL, wide, NULL, NULL, TRUE, 0, NULL, NULL, &start, &process);
    free(wide);
    if (!ok) return 127;
    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1; GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    return (int)code;
#else
    char *arguments[] = {(char *)binary, NULL};
    return tool_run(arguments, NULL);
#endif
}

static int terminal_worker(const char *source_path, const char *binary,
                           const char *status_file, const char *working_directory) {
#ifndef _WIN32
    setpgid(0, 0);
    terminal_cancelled = 0;
    signal(SIGTERM, terminal_worker_signal); signal(SIGHUP, terminal_worker_signal);
    signal(SIGINT, terminal_worker_signal);
#endif
    slim_console_init();
    setvbuf(stdout, NULL, _IONBF, 0);
    terminal_write_status(status_file, "running", 0);
    char *source = readfile(source_path);
    int code = 1;
    puts("Slim Basic\n");
    if (!source) perror(source_path);
    else {
#ifdef _WIN32
        wchar_t *wide = slim_wide(working_directory);
        int changed = wide && SetCurrentDirectoryW(wide);
        free(wide);
#else
        int changed = chdir(working_directory) == 0;
#endif
        if (!changed) fputs("Cannot enter the program's working directory.\n", stderr);
        else {
            code = compile_source(source, binary, NULL, 0);
#ifndef _WIN32
            if (terminal_cancelled) code = 130;
#endif
            if (!code) code = terminal_execute(binary);
        }
        free(source);
    }
    terminal_write_status(status_file, "finished", code);
    printf("\nProgram finished (%d). Press Enter to close this window.\n", code);
#ifndef _WIN32
    if (!terminal_cancelled && isatty(STDIN_FILENO))
#else
    if (isatty(STDIN_FILENO))
#endif
    {
        char byte;
        while (read(STDIN_FILENO, &byte, 1) == 1 && byte != '\n') {}
    }
    return code;
}

static int terminal_source_directory(const char *path, char *out, size_t capacity) {
    char current[PATH_MAX];
    if (!getcwd(current, sizeof(current))) return 0;
    if (!path || !*path) return snprintf(out, capacity, "%s", current) < (int)capacity;
    int absolute = path[0] == '/' || path[0] == '\\';
#ifdef _WIN32
    if (isalpha((unsigned char)path[0]) && path[1] == ':') absolute = 1;
#endif
    int count = snprintf(out, capacity, "%s%s%s", absolute ? "" : current, absolute ? "" : "/", path);
    if (count < 0 || (size_t)count >= capacity) return 0;
    char *slash = strrchr(out, '/');
#ifdef _WIN32
    char *backslash = strrchr(out, '\\');
    if (backslash && (!slash || backslash > slash)) slash = backslash;
#endif
    if (slash) { if (slash == out || (slash == out+2 && out[1] == ':')) slash[1] = 0; else *slash = 0; }
    return 1;
}

#ifndef _WIN32
static int terminal_find_executable(const char *name) {
    if (strchr(name, '/')) return access(name, X_OK) == 0;
    const char *path = getenv("PATH");
    if (!path) return 0;
    for (const char *at = path; ; ) {
        const char *end = strchr(at, ':');
        size_t length = end ? (size_t)(end-at) : strlen(at);
        char candidate[PATH_MAX];
        int count = snprintf(candidate, sizeof(candidate), "%.*s%s%s", (int)length, at, length ? "/" : "", name);
        if (count >= 0 && (size_t)count < sizeof(candidate) && access(candidate, X_OK) == 0) return 1;
        if (!end) break;
        at = end+1;
    }
    return 0;
}
#endif

static int terminal_start(const char *source, const char *document_path) {
    if (terminal_running()) { setmessage("A program is already running. Use Stop first."); return 0; }
    Parser parser;
    int valid = parse_source(&parser, source);
    if (!valid) { setmessage("%s", parser.error); parser_free(&parser); return 0; }
    parser_free(&parser);
    TerminalSession *session = mem(sizeof(*session));
    if (!temp_directory(session->directory, sizeof(session->directory), "slim-terminal")) { free(session); return 0; }
    if (session->directory[0] != '/'
#ifdef _WIN32
        && !(isalpha((unsigned char)session->directory[0]) && session->directory[1] == ':') && session->directory[0] != '\\'
#endif
    ) {
        char current[PATH_MAX], absolute[PATH_MAX];
        if (!getcwd(current, sizeof(current)) || snprintf(absolute, sizeof(absolute), "%s/%s", current, session->directory) >= (int)sizeof(absolute)) {
            remove_temp_tree(session->directory); free(session); return 0;
        }
        strcpy(session->directory, absolute);
    }
    char source_path[PATH_MAX+32], binary[PATH_MAX+32], working_directory[PATH_MAX];
    snprintf(source_path, sizeof(source_path), "%s/source.sb", session->directory);
    snprintf(binary, sizeof(binary), "%s/program" SLIM_EXE, session->directory);
    snprintf(session->status_file, sizeof(session->status_file), "%s/status", session->directory);
    FILE *file = slim_fopen(source_path, "wb");
    int ok = file && fwrite(source, 1, strlen(source), file) == strlen(source);
    if (file && fclose(file)) ok = 0;
    if (!terminal_source_directory(document_path, working_directory, sizeof(working_directory))) ok = 0;
#ifdef _WIN32
    if (ok) {
        char *arguments[] = {slim_executable, "--terminal-worker", source_path, binary, session->status_file, working_directory, NULL};
        char command[65536]; ok = slim_quote_args(command, sizeof(command), arguments);
        wchar_t *wide = ok ? slim_wide(command) : NULL;
        STARTUPINFOW start; PROCESS_INFORMATION process;
        ZeroMemory(&start, sizeof(start)); ZeroMemory(&process, sizeof(process)); start.cb = sizeof(start);
        HANDLE job = CreateJobObjectW(NULL, NULL);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits; ZeroMemory(&limits, sizeof(limits));
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        ok = wide && job && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        if (ok) ok = CreateProcessW(NULL, wide, NULL, NULL, FALSE, CREATE_NEW_CONSOLE|CREATE_SUSPENDED, NULL, NULL, &start, &process);
        free(wide);
        if (ok) {
            ok = AssignProcessToJobObject(job, process.hProcess);
            if (ok) { ResumeThread(process.hThread); session->process = (SlimProcess){process.hProcess, job, process.dwProcessId}; }
            else { TerminateProcess(process.hProcess, 130); CloseHandle(process.hProcess); }
            CloseHandle(process.hThread);
        }
        if (!ok && job) CloseHandle(job);
    }
#else
    char *arguments[20]; int count = 0;
    const char *custom = getenv("SLIM_TERMINAL");
    if (custom && *custom && terminal_find_executable(custom)) arguments[count++] = (char *)custom;
    else if (custom && *custom) ok = 0;
    else if (terminal_find_executable("xfce4-terminal")) {
        arguments[count++] = "xfce4-terminal"; arguments[count++] = "--disable-server";
        arguments[count++] = "--title=Slim Basic"; arguments[count++] = "--execute";
    } else if (terminal_find_executable("gnome-terminal")) {
        arguments[count++] = "gnome-terminal"; arguments[count++] = "--wait";
        arguments[count++] = "--title=Slim Basic"; arguments[count++] = "--";
    } else if (terminal_find_executable("konsole")) {
        arguments[count++] = "konsole"; arguments[count++] = "--separate";
        arguments[count++] = "--nofork"; arguments[count++] = "-e";
    } else if (terminal_find_executable("xterm")) {
        arguments[count++] = "xterm"; arguments[count++] = "-T";
        arguments[count++] = "Slim Basic"; arguments[count++] = "-e";
    } else if (terminal_find_executable("mate-terminal")) {
        arguments[count++] = "mate-terminal"; arguments[count++] = "--disable-factory";
        arguments[count++] = "--execute";
    } else ok = 0;
    arguments[count++] = slim_executable; arguments[count++] = "--terminal-worker";
    arguments[count++] = source_path; arguments[count++] = binary;
    arguments[count++] = session->status_file; arguments[count++] = working_directory; arguments[count] = NULL;
    if (ok) {
        fflush(NULL); session->process = fork();
        if (!session->process) {
            setpgid(0, 0); signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL);
            execvp(arguments[0], arguments); perror(arguments[0]); _exit(127);
        }
        ok = session->process > 0;
        if (ok) setpgid(session->process, session->process);
    }
#endif
    if (!ok) {
        remove_temp_tree(session->directory); free(session);
        setmessage("Cannot open a terminal. Install xterm, Xfce Terminal, GNOME Terminal or Konsole, or set SLIM_TERMINAL.");
        return 0;
    }
    session->next = terminal_sessions; terminal_sessions = session;
    setmessage("Running in a separate terminal window."); return 1;
}

static void terminal_stop(void) {
    int requested = 0;
    for (TerminalSession *session = terminal_sessions; session; session = session->next) {
        if (session->finished || session->stopping) continue;
        session->stopping = 1; session->stop_time = slim_ticks(); requested = 1;
#ifdef _WIN32
        TerminateJobObject(session->process.job, 130);
#else
        if (session->worker > 1) kill(-(pid_t)session->worker, SIGTERM);
        kill(-session->process, SIGTERM);
#endif
    }
    if (requested) setmessage("Stopping program...");
}

static void terminal_poll(void) {
    TerminalSession **link = &terminal_sessions;
    while (*link) {
        TerminalSession *session = *link;
        FILE *file = slim_fopen(session->status_file, "rb");
        if (file) {
            char state[16]; unsigned long worker; int code;
            if (fscanf(file, "%15s %lu %d", state, &worker, &code) == 3) {
                session->worker = worker;
                if (!strcmp(state, "finished") && !session->finished) {
                    session->finished = 1; session->exit_code = code;
                    setmessage("Program finished (%d).", code);
                }
            }
            fclose(file);
        }
        int exited = 0, code = 1;
#ifdef _WIN32
        if (WaitForSingleObject(session->process.process, 0) == WAIT_OBJECT_0) {
            code = slim_wait_process(&session->process); exited = 1;
        }
#else
        if (session->stopping && (U32)(slim_ticks()-session->stop_time) > 1000) {
            if (session->worker > 1) kill(-(pid_t)session->worker, SIGKILL);
            kill(-session->process, SIGKILL);
        }
        int status;
        if (waitpid(session->process, &status, WNOHANG) == session->process) { exited = 1; code = status_code(status); }
#endif
        if (!exited) { link = &session->next; continue; }
        if (!session->finished) setmessage(session->stopping ? "Program stopped." : "Terminal closed (%d).", code);
        remove_temp_tree(session->directory); *link = session->next; free(session);
    }
}

static void terminal_cleanup(void) {
    while (terminal_sessions) {
        TerminalSession *session = terminal_sessions;
#ifdef _WIN32
        TerminateJobObject(session->process.job, 130); slim_wait_process(&session->process);
#else
        if (!session->finished && session->worker > 1) kill(-(pid_t)session->worker, SIGKILL);
        kill(-session->process, SIGKILL); waitchild(session->process);
#endif
        remove_temp_tree(session->directory); terminal_sessions = session->next; free(session);
    }
}
