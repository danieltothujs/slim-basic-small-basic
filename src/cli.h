/* Slim Basic command-line dispatch and public help. */
static void usage(void) {
    puts("Slim Basic - Unicode browser IDE and C11 native compiler\n"
    "  slimbasic [program.sb]                Open the browser IDE\n"
    "  slimbasic --web [program.sb] [--port N] [--no-browser]\n"
    "  slimbasic --ide [program.sb]          Open the browser IDE\n"
    "  slimbasic --native-ide [program.sb]   Open the original SDL editor\n"
    "  slimbasic --build program.sb -o app   Export one standalone executable\n"
    "  slimbasic --export program.sb -o app  Same as --build\n"
    "  slimbasic --run program.sb            Compile and run\n"
    "  slimbasic --emit-c program.sb -o p.c  Emit C including the BASIC runtime\n"
    "  slimbasic --check program.sb          Validate syntax and APIs\n"
    "  slimbasic --ui-test [image.ppm]       Editor integration tests\n"
    "  slimbasic --runtime-test             Graphics runtime tests\n"
    "  slimbasic --help                     Show this help\n\n"
    "Linux: gcc -std=c11 -O2 main.c -o slimbasic -lm -ldl\n"
    "Windows/MinGW: gcc -std=c11 -O2 main.c -o slimbasic.exe -lm -lcomdlg32 -lws2_32\n"
    "Browser IDE requires a browser. Native graphics/editor require SDL2.\nLinux file dialogs require zenity or kdialog.\n"
    "Linux console export is statically linked. Linux graphics export packs\n"
    "the application, SDL2, linked dependencies and ELF loader into one file,\n"
    "using a static launcher. No static SDL/ALSA development libraries needed.\n"
    "Export needs GCC and static C libraries; Linux graphics packaging uses ldd.\n"
    "Windows graphics export uses static SDL2 development libraries/pkg-config.\n"
    "Target desktop services and graphics drivers are still required.\n"
    "Run opens a separate native terminal for program input and output.\n"
    "SLIM_TERMINAL selects a custom terminal launcher executable on Linux.\n"
    "Ctrl+plus/minus or Ctrl+mouse-wheel: editor font size; Ctrl+0 resets.\n"
    "F5 Run, F6 Stop, Ctrl+S Save, Ctrl+Shift+S Save As, Ctrl+E Export.\n"
    "Ctrl+F Find/Replace; Ctrl+Space Complete. F1 opens contextual help; documentation is in lang/docs_en.json.\n"
    "PNG/BMP images, HTTP/HTTPS assets, WAV audio, rotation and font selection are supported.\nFlickr remains unavailable. Wallpaper requires Windows or GNOME/Cinnamon.\n"
    "SLIM_CC selects the GCC-compatible compiler executable, without flags.");
}

int main(int argc, char * * argv) {
#ifdef _WIN32
    unicode_main_args(& argc, & argv);
    wchar_t self[32768];
    if (GetModuleFileNameW(NULL, self, 32768)) WideCharToMultiByte(CP_UTF8, 0, self, - 1, slim_executable, sizeof(slim_executable), NULL, NULL);
    _setmode(0, _O_BINARY);
    _setmode(1, _O_BINARY);
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    if (argc == 4 && eq(argv[1], "--worker-run")) {
        char * source = readfile(argv[2]);
        if (!source) return 1;
        _putenv_s("SLIM_COLOR", "1");
        int rc = compile_source(source, argv[3], NULL, 0);
        free(source);
        if (!rc) {
            char * args[] = { argv[3], NULL };
            rc = tool_run(args, NULL);
        }
        return rc;
    }
#else
    signal(SIGPIPE, SIG_IGN);
    ssize_t self_len = readlink("/proc/self/exe", slim_executable, sizeof(slim_executable) - 1);
    if (self_len > 0) slim_executable[self_len] = 0;
    else if (!realpath(argv[0], slim_executable)) slim_executable[0] = 0;
#endif
    if (argc == 6 && eq(argv[1], "--terminal-worker"))
        return terminal_worker(argv[2], argv[3], argv[4], argv[5]);
    if (argc == 1) return web_ide(NULL, 0, 1);
    if (eq(argv[1], "--help") || eq(argv[1], "-h")) {
        usage();
        return 0;
    }
    if (eq(argv[1], "--ui-test")) {
        test_image_path = argc > 2 ? argv[2] : NULL;
        return ide(NULL, 1);
    }
    if (eq(argv[1], "--runtime-test")) return runtime_test();
    if (eq(argv[1], "--native-ide")) return ide(argc > 2 ? argv[2] : NULL, 0);
    if (eq(argv[1], "--web") || eq(argv[1], "--ide")) {
        const char * path = NULL;
        int port = 0, browser = 1;
        for (int i = 2; i < argc; i++) {
            if (eq(argv[i], "--no-browser")) browser = 0;
            else if (eq(argv[i], "--port") && i + 1 < argc) {
                char * end;
                long value = strtol(argv[++ i], & end, 10);
                if (!* argv[i] || * end || value < 0 || value > 65535) {
                    fputs("Invalid port. Use 0 through 65535.\n", stderr);
                    return 2;
                }
                port = (int) value;
            } else if (argv[i][0] != '-' && !path) path = argv[i];
            else {
                fprintf(stderr, "Unknown argument: %s\n", argv[i]);
                return 2;
            }
        }
        return web_ide(path, port, browser);
    }
    int build = eq(argv[1], "--build") || eq(argv[1], "--export"), run = eq(argv[1], "--run"), emit = eq(argv[1], "--emit-c"), check = eq(argv[1], "--check");
    if (!build && !run && !emit && !check) {
        if (argv[1][0] == '-') {
            usage();
            return 2;
        }
        return web_ide(argv[1], 0, 1);
    }
    if (argc < 3) {
        usage();
        return 2;
    }
    const char * output = NULL;
    for (int i = 3; i < argc; i++) {
        if (eq(argv[i], "-o") && i + 1 < argc && !output) output = argv[++ i];
        else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            return 2;
        }
    }
    if ((build || emit) && !output) {
        fputs("An output path is required: -o path\n", stderr);
        return 2;
    }
    if (output) {
        if (same_file(argv[2], output) || same_file(slim_executable, output) || !strcmp(argv[2], output)) {
            fputs("Input and output must be different files.\n", stderr);
            return 2;
        }
    }
    char * s = readfile(argv[2]);
    if (!s) {
        perror(argv[2]);
        return 1;
    }
    int rc;
    if (check) {
        Parser p;
        rc = !parse_source(& p, s);
        if (rc) fprintf(stderr, "%s:%s\n", argv[2], p.error);
        else puts("OK");
        parser_free(& p);
        free(s);
        return rc;
    }
    if (run) {
        char dir[PATH_MAX];
        if (!temp_directory(dir, sizeof(dir), "slim-run")) {
            perror("mkdtemp");
            free(s);
            return 1;
        }
        char out[PATH_MAX + 32];
        snprintf(out, sizeof(out), "%s/program" SLIM_EXE, dir);
        rc = compile_source(s, out, NULL, 0);
        free(s);
        if (!rc) {
            char * args[] = { out, NULL };
            rc = tool_run(args, NULL);
        }
        slim_unlink(out);
        remove_temp_tree(dir);
        return rc;
    }
    rc = compile_source(s, output, emit ? output : NULL, !emit);
    free(s);
    return rc;
}
