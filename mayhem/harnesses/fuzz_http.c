/*
 * Raw HTTP request bytes -> teddycloud's patched CycloneTCP HTTP server
 * (httpConnectionTask: request-line/header parsing, the RTNL "*binary"
 * fallback for streams starting 00 00) -> httpServerRequestCallback and the
 * whole request_paths[] route table in src/server.c (web API, box API,
 * uploads, settings get/set, content/library handlers).
 *
 * The input is written into one end of a socketpair; the other end is the
 * connection's Socket (teddycloud's POSIX socket shim keeps just the fd), so
 * the server runs its real per-connection loop on it. The write side is then
 * shut down so every read past the input sees EOF and the connection ends.
 * A drain thread reads the responses so the server never blocks on a full
 * socket buffer. No TLS (tlsInitCallback NULL), exactly like the plain HTTP
 * port. Built twice: TC_API_PORT=0 is the web port callback
 * (httpServerWebRequestCallback), TC_API_PORT=1 the box API callback
 * (httpServerAPIRequestCallback).
 *
 * State kept across inputs on purpose: the HttpServerContext/HttpConnection
 * structs and the connection thread (re-armed per input with a fresh socket,
 * freed by socketClose), and the mutex manager. Everything an input can change
 * is reset after it (see the end of LLVMFuzzerTestOneInput): the URL cache
 * list, the SSE slots, the scratch tree and settings, the Toniebox state
 * overlays (box id/name, tag uid, stream ctx) and the web-auth tables.
 */
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>

#include "tc_common.h"
#include "core/net.h"
#include "core/socket.h"
#include "http/http_server.h"
#include "server_helpers.h"
#include "cache.h"

#ifndef TC_API_PORT
#define TC_API_PORT 0
#endif

error_t httpServerWebRequestCallback(HttpConnection *connection, const char_t *uri);
error_t httpServerAPIRequestCallback(HttpConnection *connection, const char_t *uri);
HttpAccessStatus httpServerAuthCallback(HttpConnection *connection, const char_t *user, const char_t *uri);
error_t httpServerCgiCallback(HttpConnection *connection, const char_t *param);
void sse_init(void);
void web_auth_init(void);

static HttpServerContext ctx;
static HttpConnection conn;

static void *drain(void *arg)
{
    int fd = (int)(intptr_t)arg;
    char buf[65536];
    while (read(fd, buf, sizeof(buf)) > 0)
    {
    }
    return NULL;
}

static void *conn_task(void *arg)
{
    (void)arg;
    httpConnectionTask(&conn);
    return NULL;
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    signal(SIGPIPE, SIG_IGN);
    tc_init();
    sse_init();
    web_auth_init();

    HttpServerSettings s;
    httpServerGetDefaultSettings(&s);
    s.maxConnections = 1;
    s.connections = &conn;
    osStrcpy(s.rootDirectory, settings_get_string("internal.datadirfull"));
    osStrcpy(s.defaultDocument, "index.shtm");
    s.cgiCallback = httpServerCgiCallback;
    s.uriNotFoundCallback = httpServerUriNotFoundCallback;
    s.authCallback = httpServerAuthCallback;
    s.allowOrigin = strdup(settings_get_string("core.allowOrigin"));
    s.isHttps = false;
    s.tlsInitCallback = NULL;
#if TC_API_PORT
    s.requestCallback = httpServerAPIRequestCallback;
#else
    s.requestCallback = httpServerWebRequestCallback;
#endif

    osMemset(&ctx, 0, sizeof(ctx));
    ctx.settings = s;
    ctx.connections = &conn;
    if (!osCreateSemaphore(&ctx.semaphore, 0))
        abort();
    osMemset(&conn, 0, sizeof(conn));
    if (!osCreateEvent(&conn.startEvent))
        abort();

    pthread_t t;
    if (pthread_create(&t, NULL, conn_task, NULL) != 0)
        abort();
    pthread_detach(t);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0)
        abort();

    Socket *sock = calloc(1, sizeof(Socket));
    if (!sock)
        abort();
    sock->descriptor = fds[0];

    pthread_t drainer;
    if (pthread_create(&drainer, NULL, drain, (void *)(intptr_t)fds[1]) != 0)
        abort();

    conn.settings = &ctx.settings;
    conn.serverContext = &ctx;
    conn.socket = sock;
    socketSetTimeout(conn.socket, HTTP_SERVER_TIMEOUT);
    conn.running = TRUE;
    osSetEvent(&conn.startEvent);

    size_t off = 0;
    while (off < size)
    {
        ssize_t n = send(fds[1], data + off, size - off, MSG_NOSIGNAL);
        if (n <= 0)
            break;
        off += (size_t)n;
    }
    shutdown(fds[1], SHUT_WR);

    /* the connection task releases the semaphore once it closed the socket */
    osWaitForSemaphore(&ctx.semaphore, INFINITE_DELAY);
    pthread_join(drainer, NULL);
    close(fds[1]);

    /* process-global server state an input can change, reset like a fresh start:
       the URL cache list (cache_add), SSE subscriber slots, and the web-auth tables
       (users, sessions, login rate-limit buckets); web_auth_init() clears sessions and
       buckets and reloads users from the users file tc_reset() just removed.
       Box_State_Overlay[] (toniebox_state.c) holds box.id/name pointers into the
       settings tc_reset() frees, plus the RTNL tag uid/valid/audio_id and the
       box stream ctx (its stream task has ended before the handler returned), so
       toniebox_state_init() zeroes it like main() does at startup */
    cache_deinit();
    sse_init();
    tc_reset();
    toniebox_state_init();
    web_auth_init();
    return 0;
}
