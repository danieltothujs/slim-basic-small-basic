/* Slim Basic local browser host. Author: Tóth Dániel <tothd@ujs.sk>.
 * Only loopback sockets are accepted. A random session token protects every
 * API, including reads. Native jobs run through the existing editor services.
 */
#ifdef _WIN32
/* winsock2 must precede windows.h; platform.h owns those includes. */
typedef SOCKET WebSocket;
#define WEB_INVALID INVALID_SOCKET
#define web_close closesocket
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
typedef int WebSocket;
#define WEB_INVALID (-1)
#define web_close close
#endif
#include "web_assets.h"

#define WEB_CLIENTS 16
#define WEB_HEADER_LIMIT 8192u
#define WEB_REQUEST_LIMIT (EDIT_LIMIT + WEB_HEADER_LIMIT + 1u)

typedef struct {
    WebSocket socket;
    char *request;
    size_t used, capacity, header_size, body_size;
    char *response;
    size_t response_size, sent;
    U32 started;
} WebClient;

typedef struct {
    char token[65], host[64], origin[96];
    WebSocket listener;
    WebClient clients[WEB_CLIENTS];
    unsigned document_revision, save_revision;
    int port, stopping;
} WebServer;

static volatile sig_atomic_t web_interrupted;
#ifndef _WIN32
static pid_t web_browser_process;
#endif
static void web_signal(int signal_number) {
    (void)signal_number;
    web_interrupted = 1;
}

static int web_nonblocking(WebSocket socket) {
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(socket, FIONBIO, &mode) == 0;
#else
    return fcntl(socket, F_SETFL, fcntl(socket, F_GETFL) | O_NONBLOCK) == 0;
#endif
}

static int web_would_block(void) {
#ifdef _WIN32
    int error = WSAGetLastError();
    return error == WSAEWOULDBLOCK || error == WSAEINTR;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}

static void web_drop_client(WebClient *client) {
    if (client->socket != WEB_INVALID) web_close(client->socket);
    free(client->request);
    free(client->response);
    memset(client, 0, sizeof(*client));
    client->socket = WEB_INVALID;
}

static void web_reply(WebClient *client, int status, const char *type,
                      const char *body) {
    const char *reason = status == 200 ? "OK" : status == 400 ? "Bad Request" :
                         status == 403 ? "Forbidden" : status == 404 ? "Not Found" :
                         status == 409 ? "Conflict" : status == 413 ? "Content Too Large" :
                         "Error";
    const char *policy = "default-src 'none'; script-src 'self'; style-src 'self'; "
                         "connect-src 'self'; img-src 'self' data:; font-src 'self'; "
                         "base-uri 'none'; frame-ancestors 'none'; form-action 'none'";
    size_t length = strlen(body), capacity = length + 1536;
    client->response = mem(capacity);
    int header = snprintf(client->response, capacity,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Connection: close\r\nCache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"
        "Content-Security-Policy: %s\r\n\r\n", status, reason, type, length, policy);
    memcpy(client->response + header, body, length);
    client->response_size = (size_t)header + length;
}

static void web_text(WebClient *client, int status, const char *body) {
    web_reply(client, status, "text/plain; charset=utf-8", body);
}

/* JSON escapes controls while leaving valid UTF-8 unchanged. Child output can
 * end between UTF-8 bytes; TextDecoder in the browser replaces only that
 * transient suffix, and the next state contains the complete byte sequence. */
static char *web_json_string(const char *value) {
    size_t capacity = strlen(value) * 6 + 3;
    char *result = mem(capacity), *out = result;
    *out++ = '"';
    for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
        if (*p == '"' || *p == '\\') {
            *out++ = '\\';
            *out++ = (char)*p;
        } else if (*p < 32) {
            snprintf(out, 7, "\\u%04x", *p);
            out += 6;
        } else {
            *out++ = (char)*p;
        }
    }
    *out++ = '"';
    *out = 0;
    return result;
}

static void web_state(WebServer *server, WebClient *client) {
    char *output = web_json_string(strstr(ed.message, "Export failed") ? ed.console : "");
    char *message = web_json_string(ed.message);
    char *path = web_json_string(ed.path);
    size_t capacity = strlen(output) + strlen(message) + strlen(path) + 512;
    char *body = mem(capacity);
    snprintf(body, capacity,
        "{\"diagnostic\":%s,\"message\":%s,\"path\":%s,\"running\":%s,"
        "\"busy\":%s,\"documentRevision\":%u,\"saveRevision\":%u}",
        output, message, path, (ed.child || terminal_running()) ? "true" : "false",
        file_busy() ? "true" : "false", server->document_revision, server->save_revision);
    web_reply(client, 200, "application/json; charset=utf-8", body);
    free(body); free(output); free(message); free(path);
}

static void web_document(WebClient *client) {
    char *text = web_json_string(ed.text), *saved = web_json_string(ed.saved);
    char *path = web_json_string(ed.path);
    size_t capacity = strlen(text) + strlen(saved) + strlen(path) + 64;
    char *body = mem(capacity);
    snprintf(body, capacity, "{\"text\":%s,\"saved\":%s,\"path\":%s}", text, saved, path);
    web_reply(client, 200, "application/json; charset=utf-8", body);
    free(text); free(saved); free(path); free(body);
}

static void web_docs(WebClient *client,const char *language) {
    char *body=docs_read(language);
    if(!body){web_text(client,404,"Documentation is missing. Keep lang/docs_en.json beside the executable.");return;}
    web_reply(client,200,"application/json; charset=utf-8",body);free(body);
}
static void web_languages(WebClient *client) {
    char directory[PATH_MAX];docs_directory(directory,sizeof(directory));int count;
    char **list=slim_list_dir(directory,&count);char body[8192]="[";size_t used=1;
    for(int i=0;i<count;i++){size_t len=strlen(list[i]);
        if(len>10 && !strncmp(list[i],"docs_",5) && !strcmp(list[i]+len-5,".json")){
            list[i][len-5]=0;const char *language=list[i]+5;
            if(docs_language_valid(language) && used+strlen(language)+5<sizeof(body)){int n=snprintf(body+used,sizeof(body)-used,"%s\"%s\"",used>1?",":"",language);used+=(size_t)n;}
        }free(list[i]);
    }free(list);snprintf(body+used,sizeof(body)-used,"]");web_reply(client,200,"application/json; charset=utf-8",body);
}

static void web_catalog(WebClient *client) {
    /* The compiler and editor share the same catalogue and examples. */
    size_t capacity = 1024 * 1024, used = 0;
    char *body = mem(capacity);
    body[used++] = '[';
    const API *lists[] = {keywords, methods, properties};
    size_t sizes[] = {LEN(keywords), LEN(methods), LEN(properties)};
    int first = 1;
    for (size_t group = 0; group < LEN(lists); group++) {
        for (size_t i = 0; i < sizes[group]; i++) {
            const API *api = lists[group] + i;
            char *name = web_json_string(api->name), *help = web_json_string(api->help);
            char *example = web_json_string(api->example);
            int n = snprintf(body + used, capacity - used,
                "%s{\"name\":%s,\"help\":%s,\"example\":%s,\"kind\":%zu,\"args\":%d}",
                first ? "" : ",", name, help, example, group, api->args);
            free(name); free(help); free(example);
            if (n < 0 || (size_t)n >= capacity - used) {
                free(body); web_text(client, 500, "Catalogue is too large."); return;
            }
            used += (size_t)n;
            first = 0;
        }
    }
    body[used++] = ']'; body[used] = 0;
    web_reply(client, 200, "application/json; charset=utf-8", body);
    free(body);
}

static int web_set_source(WebClient *client, const char *body) {
    if (file_busy()) {
        web_text(client, 409, "Wait for the file dialog or export to finish.");
        return 0;
    }
    if (strlen(body) > EDIT_LIMIT) {
        web_text(client, 413, "Source limit: 16 MiB."); return 0;
    }
    char *copy = dupstr(body);
    free(ed.text); ed.text = copy; ed.len = strlen(copy);
    ed.cur = ed.anchor = 0;
    reindex();
    return 1;
}

static void web_route(WebServer *server, WebClient *client) {
    char method[8], path[256], version[16];
    if (sscanf(client->request, "%7s %255s %15s", method, path, version) != 3 ||
        strcmp(version, "HTTP/1.1")) {
        web_text(client, 400, "Invalid HTTP request."); return;
    }
    char host[128] = "", origin[128] = "", token[128] = "";
    int host_count = 0, origin_count = 0, token_count = 0;
    char *line = strstr(client->request, "\r\n") + 2;
    while (*line && strncmp(line, "\r\n", 2)) {
        char *end = strstr(line, "\r\n");
        if (!end) { web_text(client, 400, "Invalid headers."); return; }
        char *colon = memchr(line, ':', (size_t)(end - line));
        if (!colon) { web_text(client, 400, "Invalid header."); return; }
        size_t key_length = (size_t)(colon - line);
        char *value = colon + 1;
        while (value < end && (*value == ' ' || *value == '\t')) value++;
        size_t length = (size_t)(end - value);
        while (length && (value[length-1] == ' ' || value[length-1] == '\t')) length--;
        char *target = NULL;
        if (key_length == 4 && !strncasecmp(line, "Host", 4)) { target = host; host_count++; }
        if (key_length == 6 && !strncasecmp(line, "Origin", 6)) { target = origin; origin_count++; }
        if (key_length == 12 && !strncasecmp(line, "X-Slim-Token", 12)) { target = token; token_count++; }
        if (target) {
            if (length >= 128) { web_text(client, 400, "Header too long."); return; }
            memcpy(target, value, length); target[length] = 0;
        }
        line = end + 2;
    }
    if (host_count != 1 || strcmp(host, server->host) || origin_count > 1 ||
        (origin_count && strcmp(origin, server->origin))) {
        web_text(client, 403, "Only the local Slim Basic session is allowed."); return;
    }
    if (!strcmp(method, "GET")) {
        if (!strcmp(path, "/")) { web_reply(client, 200, "text/html; charset=utf-8", web_html); return; }
        if (!strcmp(path, "/style.css")) { web_reply(client, 200, "text/css; charset=utf-8", web_css); return; }
        if (!strcmp(path, "/app.js")) { web_reply(client, 200, "text/javascript; charset=utf-8", web_js); return; }
        if (!strcmp(path, "/favicon.ico")) { web_text(client, 200, ""); return; }
    }
    if (token_count != 1 || strcmp(token, server->token)) {
        web_text(client, 403, "Invalid Slim Basic session token."); return;
    }
    if (!strcmp(method, "GET")) {
        if (!strcmp(path, "/api/state")) web_state(server, client);
        else if (!strcmp(path, "/api/document")) web_document(client);
        else if (!strcmp(path, "/api/catalog")) web_catalog(client);
        else if (!strcmp(path,"/api/languages")) web_languages(client);
        else if (!strncmp(path,"/api/docs?lang=",15)) web_docs(client,path+15);
        else web_text(client, 404, "Unknown endpoint.");
        return;
    }
    if (strcmp(method, "POST")) { web_text(client, 400, "Use GET or POST."); return; }
    char *body = client->request + client->header_size;
    if (memchr(body, 0, client->body_size)) { web_text(client, 400, "NUL bytes are not supported."); return; }
    if (!strcmp(path, "/api/stop")) { terminal_stop(); stop_program(); web_state(server, client); return; }
    if (!strcmp(path, "/api/shutdown")) {
        server->stopping = 1;
        web_text(client, 200, "Slim Basic has closed. You may close this tab."); return;
    }
    if (strcmp(path, "/api/check") && strcmp(path, "/api/run") &&
        strcmp(path, "/api/save") && strcmp(path, "/api/save-as") &&
        strcmp(path, "/api/open") && strcmp(path, "/api/new") &&
        strcmp(path, "/api/export")) {
        web_text(client, 404, "Unknown endpoint."); return;
    }
    if (!web_set_source(client, body)) return;
    if (!strcmp(path, "/api/check")) {
        Parser parser;
        int ok = parse_source(&parser, ed.text);
        char *error = web_json_string(ok ? "" : parser.error);
        char response[8192];
        snprintf(response, sizeof(response), "{\"ok\":%s,\"error\":%s}", ok ? "true" : "false", error);
        free(error); parser_free(&parser);
        web_reply(client, 200, "application/json; charset=utf-8", response);
        return;
    }
    if (!strcmp(path, "/api/run")) {
        if (!terminal_start(ed.text, ed.path)) { web_text(client, 409, ed.message); return; }
    }
    else if (!strcmp(path, "/api/save")) {
        if (*ed.path) { if (save_document(ed.path)) server->save_revision++; }
        else path_dialog(2);
    } else if (!strcmp(path, "/api/save-as")) path_dialog(2);
    else if (!strcmp(path, "/api/open")) path_dialog(1);
    else if (!strcmp(path, "/api/export")) path_dialog(3);
    else if (!strcmp(path, "/api/new")) {
        new_document("", NULL); server->document_revision++; server->save_revision++;
        setmessage("New program.");
    }
    web_state(server, client);
}

/* Reject ambiguous HTTP framing rather than supporting pipelining, chunked
 * requests, compression or multiple lengths. Each connection carries one
 * bounded request and one response. */
static int web_parse_headers(WebClient *client) {
    char *end = strstr(client->request, "\r\n\r\n");
    if (!end) {
        if (client->used >= WEB_HEADER_LIMIT) web_text(client, 413, "Headers are too large.");
        return 0;
    }
    client->header_size = (size_t)(end - client->request) + 4;
    if (client->header_size > WEB_HEADER_LIMIT) { web_text(client, 413, "Headers are too large."); return 0; }
    char *line = strstr(client->request, "\r\n") + 2;
    int lengths = 0;
    while (line < end) {
        char *next = strstr(line, "\r\n");
        if (!strncasecmp(line, "Transfer-Encoding:", 18)) {
            web_text(client, 400, "Transfer encoding is unsupported."); return 0;
        }
        if (!strncasecmp(line, "Content-Length:", 15)) {
            char *value = line + 15;
            while (*value == ' ' || *value == '\t') value++;
            if (++lengths > 1 || !isdigit((unsigned char)*value)) {
                web_text(client, 400, "Invalid content length."); return 0;
            }
            errno = 0;
            char *tail;
            unsigned long long length = strtoull(value, &tail, 10);
            while (tail < next && (*tail == ' ' || *tail == '\t')) tail++;
            if (errno || tail != next || length > EDIT_LIMIT) {
                web_text(client, 413, "Body limit: 16 MiB."); return 0;
            }
            client->body_size = (size_t)length;
        }
        line = next + 2;
    }
    return 1;
}

static void web_read_client(WebServer *server, WebClient *client) {
    char buffer[16384];
    int count = recv(client->socket, buffer, sizeof(buffer), 0);
    if (count <= 0) {
        if (count == 0 || !web_would_block()) web_drop_client(client);
        return;
    }
    size_t needed = client->used + (size_t)count + 1;
    if (needed > WEB_REQUEST_LIMIT) { web_text(client, 413, "Request too large."); return; }
    if (needed > client->capacity) {
        size_t capacity = needed * 2;
        if (capacity > WEB_REQUEST_LIMIT) capacity = WEB_REQUEST_LIMIT;
        char *request = realloc(client->request, capacity);
        if (!request) { web_drop_client(client); return; }
        client->request = request; client->capacity = capacity;
    }
    memcpy(client->request + client->used, buffer, (size_t)count);
    client->used += (size_t)count; client->request[client->used] = 0;
    if (!client->header_size && !web_parse_headers(client)) return;
    if (!client->response && client->used >= client->header_size + client->body_size) {
        if (client->used != client->header_size + client->body_size) {
            web_text(client, 400, "Unexpected request bytes."); return;
        }
        web_route(server, client);
    }
}

static int web_random_token(char token[65]) {
    unsigned char bytes[32];
#ifdef _WIN32
    typedef BOOLEAN (WINAPI *RandomFunction)(void *, ULONG);
    HMODULE library = LoadLibraryW(L"advapi32.dll");
    FARPROC symbol = library ? GetProcAddress(library, "SystemFunction036") : NULL;
    RandomFunction random = NULL;
    memcpy(&random, &symbol, sizeof(random));
    int ok = random && random(bytes, sizeof(bytes));
    if (library) FreeLibrary(library);
    if (!ok) return 0;
#else
    FILE *random = fopen("/dev/urandom", "rb");
    if (!random) return 0;
    int ok = fread(bytes, 1, sizeof(bytes), random) == sizeof(bytes);
    fclose(random);
    if (!ok) return 0;
#endif
    for (size_t i = 0; i < sizeof(bytes); i++) snprintf(token + i * 2, 3, "%02x", bytes[i]);
    return 1;
}

static void web_open_browser(const char *url) {
#ifdef _WIN32
    /* ShellExecuteW is loaded dynamically; compiler/runtime CLI stays headless. */
    HMODULE shell = LoadLibraryW(L"shell32.dll");
    typedef HINSTANCE (WINAPI *OpenFunction)(HWND,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR,INT);
    FARPROC symbol = shell ? GetProcAddress(shell, "ShellExecuteW") : NULL;
    OpenFunction open_url = NULL;
    memcpy(&open_url, &symbol, sizeof(open_url));
    wchar_t *wide = slim_wide(url);
    if (open_url && wide) open_url(NULL,L"open",wide,NULL,NULL,SW_SHOWNORMAL);
    free(wide); if (shell) FreeLibrary(shell);
#else
    pid_t process = fork();
    if (!process) {
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); if (null > 2) close(null); }
        execlp("xdg-open", "xdg-open", url, (char *)NULL);
        _exit(127);
    }
    /* A short-lived opener is reaped without waiting in the HTTP loop. */
    if (process > 0) web_browser_process = process;
#endif
}

static void web_cleanup_jobs(void) {
    terminal_cleanup();
#ifdef _WIN32
    if (ed.child) {
        TerminateJobObject(ed.child_process.job, 130);
        slim_wait_process(&ed.child_process);
        CloseHandle(ed.child_in_handle); CloseHandle(ed.child_out_handle);
    }
    if (native_job.kind == 4) {
        TerminateJobObject(native_job.process.job, 130);
        slim_wait_process(&native_job.process);
        CloseHandle(native_job.reader);
    }
    /* Native common-dialog threads belong to this process and disappear when
     * it exits. Their shared state remains alive until main returns. */
#else
    if (ed.child) {
        kill(-ed.child, SIGKILL); waitchild(ed.child);
        close(ed.child_in); close(ed.child_out);
    }
    if (native_job.kind) {
        kill(-native_job.pid, SIGKILL);
        if (!native_job.exited) waitchild(native_job.pid);
        close(native_job.reader);
    }
#endif
    if (*ed.run_dir) remove_temp_tree(ed.run_dir);
    if (*native_job.workdir) remove_temp_tree(native_job.workdir);
    free_snapshots(ed.undo, &ed.nu); free_snapshots(ed.redo, &ed.nr);
    free(ed.text); free(ed.saved); free(ed.lines);
}

static int web_ide(const char *path, int port, int open_browser) {
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2,2), &data)) { fputs("Cannot initialize local networking.\n", stderr); return 1; }
#endif
    WebServer *server = mem(sizeof(*server));
    for (size_t i = 0; i < WEB_CLIENTS; i++) server->clients[i].socket = WEB_INVALID;
    server->listener = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons((uint16_t)port);
    if (server->listener == WEB_INVALID || !web_random_token(server->token) ||
        bind(server->listener, (struct sockaddr *)&address, sizeof(address)) ||
        listen(server->listener, WEB_CLIENTS) || !web_nonblocking(server->listener)) {
        fputs("Slim Basic: cannot start the local browser host.\n", stderr);
        if (server->listener != WEB_INVALID) web_close(server->listener);
        free(server); return 1;
    }
#ifndef _WIN32
    fcntl(server->listener, F_SETFD, FD_CLOEXEC);
#endif
#ifdef _WIN32
    int address_size = sizeof(address);
#else
    socklen_t address_size = sizeof(address);
#endif
    getsockname(server->listener, (struct sockaddr *)&address, &address_size);
    server->port = ntohs(address.sin_port);
    snprintf(server->host, sizeof(server->host), "127.0.0.1:%d", server->port);
    snprintf(server->origin, sizeof(server->origin), "http://%s", server->host);
    memset(&ed, 0, sizeof(ed));
    ed.w = 1200; ed.h = 800; ed.goal = -1;
#ifndef _WIN32
    ed.child_in = ed.child_out = -1;
#endif
    ed.text = dupstr(""); ed.saved = dupstr("");
    const char *welcome = "";
    char *loaded = path ? readfile(path) : NULL;
    if (path && !loaded) {
        perror(path); web_close(server->listener); free(server);
        free(ed.text); free(ed.saved); return 1;
    }
    new_document(loaded ? loaded : welcome, path);
    free(loaded);
    setmessage("Ready. Create something with Slim Basic.");
    server->document_revision = 1; server->save_revision = 1;
    char url[256];
    snprintf(url, sizeof(url), "%s/#%s", server->origin, server->token);
    printf("Slim Basic\n%s\n", url);
    fflush(stdout);
    if (open_browser) web_open_browser(url);
    web_interrupted = 0;
    signal(SIGINT, web_signal); signal(SIGTERM, web_signal);
    U32 shutdown_started = 0;
    while (!web_interrupted) {
#ifndef _WIN32
        if (web_browser_process > 0) {
            int status;
            if (waitpid(web_browser_process, &status, WNOHANG) == web_browser_process)
                web_browser_process = 0;
        }
#endif
        terminal_poll();
        poll_program();
        unsigned old_document = slim_document_revision, old_save = slim_save_revision;
        poll_native_job();
        if (old_document != slim_document_revision) server->document_revision++;
        if (old_save != slim_save_revision) server->save_revision++;
        if (server->stopping && !shutdown_started) shutdown_started = slim_ticks();
        if (server->stopping && (U32)(slim_ticks() - shutdown_started) > 250) break;
        fd_set readers, writers;
        FD_ZERO(&readers); FD_ZERO(&writers);
        if (!server->stopping) FD_SET(server->listener, &readers);
        WebSocket maximum = server->listener;
        for (size_t i = 0; i < WEB_CLIENTS; i++) {
            WebClient *client = server->clients + i;
            if (client->socket == WEB_INVALID) continue;
            if ((U32)(slim_ticks() - client->started) > 15000) { web_drop_client(client); continue; }
            if (client->response) FD_SET(client->socket, &writers);
            else FD_SET(client->socket, &readers);
            if (client->socket > maximum) maximum = client->socket;
        }
        struct timeval timeout = {0, 10000};
        int ready = select((int)(maximum + 1), &readers, &writers, NULL, &timeout);
        if (ready < 0) { if (web_would_block()) continue; break; }
        if (!server->stopping && FD_ISSET(server->listener, &readers)) {
            WebSocket socket = accept(server->listener, NULL, NULL);
            if (socket != WEB_INVALID) {
                size_t slot = 0;
                while (slot < WEB_CLIENTS && server->clients[slot].socket != WEB_INVALID) slot++;
#ifndef _WIN32
                if (socket >= FD_SETSIZE) slot = WEB_CLIENTS;
                fcntl(socket, F_SETFD, FD_CLOEXEC);
#endif
                if (slot == WEB_CLIENTS || !web_nonblocking(socket)) web_close(socket);
                else { server->clients[slot].socket = socket; server->clients[slot].started = slim_ticks(); }
            }
        }
        for (size_t i = 0; i < WEB_CLIENTS; i++) {
            WebClient *client = server->clients + i;
            if (client->socket == WEB_INVALID) continue;
            if (client->response && FD_ISSET(client->socket, &writers)) {
                size_t remaining = client->response_size - client->sent;
                int count = send(client->socket, client->response + client->sent,
                                 (int)(remaining > 65536 ? 65536 : remaining), 0);
                if (count > 0) {
                    client->sent += (size_t)count;
                    if (client->sent == client->response_size) web_drop_client(client);
                } else if (!web_would_block()) web_drop_client(client);
            } else if (!client->response && FD_ISSET(client->socket, &readers)) web_read_client(server, client);
        }
    }
    for (size_t i = 0; i < WEB_CLIENTS; i++) web_drop_client(server->clients + i);
    web_close(server->listener); web_cleanup_jobs(); free(server);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
