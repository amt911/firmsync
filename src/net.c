/* curl.h needs fd_set, which newlib only declares outside strict C99. */
#define _DEFAULT_SOURCE
#include "net.h"

#include <3ds.h>
#include <curl/curl.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

#include "core/perf.h"
#include "core/token.h"
#include "log.h"
#include "version.h"
#include "work.h"

#define SOC_ALIGN 0x1000
#define SOC_BUFFERSIZE 0x100000
#define CA_BUNDLE "romfs:/cacert.pem"
#define MAX_HEADERS (16 * 1024)
#define MAX_KEPT_CONNECTIONS 3L
#define BIG_BODY (256 * 1024) /* from here on a body is a download: its speed goes to the log */
#define AHEAD_BODY (64 * 1024) /* from here on it goes before the drawing; not sooner, the TLS handshake would stop the screen */
#define KEPT_SECONDS 20L /* an idle connection older than this is not used again: sleep or a Wi-Fi change may have killed it */

typedef struct {
    uint8_t *data;
    size_t len, cap, max;
    bool too_big;
    fs_net_chunk chunk; /* when set, the body goes here piece by piece and nothing is kept in memory */
    void *chunk_ctx;
    u64 first, last, storing; /* system ticks: first and last piece, and the time spent keeping them */
} sink;

/* One curl_easy_perform. The worker runs it; the main thread looks at it once per frame. */
typedef struct {
    CURL *c;
    fs_net_progress fn;
    void *ctx;
    LightLock lock;         /* the next three belong to both threads */
    curl_off_t done, total;
    bool cancel;            /* fn said no: it sticks */
    CURLcode cc;            /* the rest is the worker's until the job ends */
    long status, connections;
    curl_off_t connect_us;
    int rcvbuf;
    uint32_t ticks; /* calls of show_progress; the main thread's */
} transfer;

/* One handle for every request: curl keeps its open connections and TLS sessions in it. Every option is dropped after each request. */
static CURL *handle;
/* The soc buffer must outlive socExit; it is owned by the net layer for the app's lifetime. */
static u32 *soc_buffer;
static fs_net_stats stats;
static char github_token[FS_GITHUB_TOKEN_MAX]; /* a secret: never in a message or in the log */
static bool github_token_refused;

void fs_net_set_github_token(const char *token)
{
    snprintf(github_token, sizeof(github_token), "%s", token != NULL ? token : "");
    github_token_refused = false;
}

bool fs_net_github_token_refused(void)
{
    return github_token_refused;
}

void fs_net_stats_take(fs_net_stats *out)
{
    *out = stats;
    memset(&stats, 0, sizeof(stats));
}

/* `connect_us` covers the whole request, redirects included; it means nothing when every connection was a kept one. */
static void stats_add(long connections, curl_off_t connect_us)
{
    stats.requests++;
    if (connections > 0) {
        stats.connections += (uint32_t)connections;
        stats.connect_ms += (uint32_t)(connect_us / 1000);
    }
}

bool fs_net_init(fs_lang lang, char *err, size_t errlen)
{
    soc_buffer = memalign(SOC_ALIGN, SOC_BUFFERSIZE);
    if (soc_buffer == NULL) {
        snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory for the network.", "Sin memoria para la red."));
        return false;
    }
    Result rc = socInit(soc_buffer, SOC_BUFFERSIZE);
    if (R_FAILED(rc)) {
        free(soc_buffer);
        soc_buffer = NULL;
        snprintf(err, errlen,
                 FS_TR(lang, "Could not start the network (socInit 0x%08lX). Is Wi-Fi on?", "No se pudo iniciar la red (socInit 0x%08lX). ¿Wi-Fi activado?"),
                 (unsigned long)rc);
        return false;
    }
    CURLcode cc = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (cc != CURLE_OK) {
        socExit();
        free(soc_buffer);
        soc_buffer = NULL;
        snprintf(err, errlen, FS_TR(lang, "Could not start cURL (%d).", "No se pudo iniciar cURL (%d)."), (int)cc);
        return false;
    }
    return true;
}

void fs_net_exit(void)
{
    if (soc_buffer != NULL) {
        curl_easy_cleanup(handle); /* closes the kept connections; NULL is fine */
        handle = NULL;
        curl_global_cleanup();
        socExit();
        free(soc_buffer);
        soc_buffer = NULL;
    }
}

static bool sink_add(sink *s, const void *p, size_t n)
{
    if (s->len + n > s->max) {
        s->too_big = true;
        return false;
    }
    if (s->chunk != NULL) {
        if (!s->chunk(s->chunk_ctx, p, n)) {
            return false;
        }
        s->len += n;
        return true;
    }
    if (s->len + n + 1 > s->cap) {
        size_t cap = s->cap ? s->cap : 16384;
        while (cap < s->len + n + 1) {
            cap *= 2;
        }
        if (cap > s->max + 1) {
            cap = s->max + 1;
        }
        uint8_t *d = realloc(s->data, cap);
        if (d == NULL) {
            return false;
        }
        s->data = d;
        s->cap = cap;
    }
    memcpy(s->data + s->len, p, n);
    s->len += n;
    s->data[s->len] = '\0';
    return true;
}

static size_t on_body(char *p, size_t size, size_t n, void *ud)
{
    sink *s = ud;
    u64 before = svcGetSystemTick();
    if (s->first == 0) {
        s->first = before;
    }
    bool ok = sink_add(s, p, size * n);
    s->last = svcGetSystemTick();
    s->storing += s->last - before;
    if (s->len >= AHEAD_BODY) {
        fs_work_ahead();
    }
    return ok ? size * n : 0;
}

static size_t on_header(char *p, size_t size, size_t n, void *ud)
{
    sink *s = ud;
    /* A redirect starts a new header block: keep only the last response's headers. */
    if (size * n >= 5 && memcmp(p, "HTTP/", 5) == 0) {
        s->len = 0;
    }
    return sink_add(s, p, size * n) ? size * n : 0;
}

/* Main thread: passes the numbers on and keeps a "no". */
static void show_progress(void *ud)
{
    transfer *t = ud;
    if (t->fn == NULL) {
        return;
    }
    LightLock_Lock(&t->lock);
    uint64_t done = (uint64_t)t->done, total = (uint64_t)t->total;
    LightLock_Unlock(&t->lock);
    t->ticks++;
    if (!t->fn(t->ctx, done, total)) {
        LightLock_Lock(&t->lock);
        t->cancel = true;
        LightLock_Unlock(&t->lock);
    }
}

/* curl's own callback, on the worker: only copies the numbers. */
static int on_progress(void *ud, curl_off_t total, curl_off_t done, curl_off_t ut, curl_off_t un)
{
    (void)ut;
    (void)un;
    transfer *t = ud;
    LightLock_Lock(&t->lock);
    t->done = done;
    t->total = total;
    LightLock_Unlock(&t->lock);
    if (!fs_work_on_worker()) {
        show_progress(t); /* no worker thread: nobody else is drawing */
    }
    LightLock_Lock(&t->lock);
    bool cancel = t->cancel;
    LightLock_Unlock(&t->lock);
    return cancel ? 1 : 0;
}

/* Before the connection opens. The console's own buffer is 8 KiB: the server sends no more than that per round trip, about 330 KiB/s
 * at 25 ms. Only ever raised; a size that is refused leaves it as it was, only slower. */
static int on_socket(void *ud, curl_socket_t fd, curlsocktype purpose)
{
    (void)ud;
    static const int sizes[] = {64 * 1024, 32 * 1024};
    int now = 0;
    socklen_t len = sizeof(now);
    if (purpose != CURLSOCKTYPE_IPCXN || getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &now, &len) != 0) {
        return CURL_SOCKOPT_OK;
    }
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]) && now < sizes[i]; i++) {
        if (setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &sizes[i], sizeof(sizes[i])) == 0) {
            break;
        }
    }
    return CURL_SOCKOPT_OK;
}

static void transfer_job(void *ud)
{
    transfer *t = ud;
    t->cc = curl_easy_perform(t->c);
    curl_easy_getinfo(t->c, CURLINFO_RESPONSE_CODE, &t->status);
    curl_easy_getinfo(t->c, CURLINFO_NUM_CONNECTS, &t->connections);
    curl_easy_getinfo(t->c, CURLINFO_APPCONNECT_TIME_T, &t->connect_us);
    curl_socket_t fd = CURL_SOCKET_BAD;
    socklen_t len = sizeof(t->rcvbuf);
    if (curl_easy_getinfo(t->c, CURLINFO_ACTIVESOCKET, &fd) != CURLE_OK || fd == CURL_SOCKET_BAD ||
        getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &t->rcvbuf, &len) != 0) {
        t->rcvbuf = -1;
    }
}

static uint32_t ticks_ms(u64 ticks)
{
    return (uint32_t)((double)ticks / CPU_TICKS_PER_MSEC);
}

static bool net_perform(const char *url, const char *accept, bool with_token, bool gzip, size_t max_len, fs_net_progress progress, void *ctx,
                        fs_net_chunk chunk, void *chunk_ctx, fs_net_response *resp, fs_lang lang, char *err, size_t errlen)
{
    memset(resp, 0, sizeof(*resp));
    if (handle == NULL) {
        handle = curl_easy_init();
    }
    CURL *c = handle;
    if (c == NULL) {
        snprintf(err, errlen, "%s", FS_TR(lang, "Could not set up the connection (out of memory). Close other apps and try again.", "No se pudo preparar la conexión (sin memoria). Cierra otras apps e inténtalo de nuevo."));
        return false;
    }
    sink body = {.max = max_len, .chunk = chunk, .chunk_ctx = chunk_ctx};
    sink head = {.max = MAX_HEADERS};
    transfer t = {.c = c, .fn = progress, .ctx = ctx};
    LightLock_Init(&t.lock);
    struct curl_slist *hdrs = NULL;
    if (accept != NULL) {
        char line[96];
        snprintf(line, sizeof(line), "Accept: %s", accept);
        hdrs = curl_slist_append(hdrs, line);
    }
    if (with_token) {
        /* curl sends a custom Authorization header to the first host only: a redirect elsewhere goes without it
         * (CURLOPT_UNRESTRICTED_AUTH stays 0) */
        char line[FS_GITHUB_TOKEN_MAX + 32];
        snprintf(line, sizeof(line), "Authorization: Bearer %s", github_token);
        hdrs = curl_slist_append(hdrs, line);
    }

    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "FirmSync/" FIRMSYNC_VERSION);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https");
    if (gzip) {
        curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "gzip"); /* ignored by a curl without zlib */
    }
    curl_easy_setopt(c, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)max_len); /* a Content-Length over the cap fails early */
    if (chunk != NULL) {
        curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L); /* an HTTP error page is never handed to the chunk writer */
    }
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_CAINFO, CA_BUNDLE);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L); /* the default, stated: never 0 */
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 512L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, on_header);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &head);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &t);
    curl_easy_setopt(c, CURLOPT_SOCKOPTFUNCTION, on_socket);
    curl_easy_setopt(c, CURLOPT_MAXCONNECTS, MAX_KEPT_CONNECTIONS);
    curl_easy_setopt(c, CURLOPT_MAXAGE_CONN, KEPT_SECONDS);

    fs_work_run(transfer_job, &t, show_progress, &t);
    show_progress(&t); /* the final numbers */
    CURLcode cc = t.cc;
    resp->status = t.status;
    stats_add(t.connections, t.connect_us);
    if (body.len >= BIG_BODY) {
        char line[200];
        fs_perf_transfer_line(body.len, ticks_ms(body.last - body.first), ticks_ms(body.storing), t.ticks, t.rcvbuf, line, sizeof(line));
        fs_log("%s", line);
    }
    curl_easy_reset(c); /* no option outlives its request (they point into this stack frame); the connections stay */
    curl_slist_free_all(hdrs);

    if (cc != CURLE_OK) {
        if (body.too_big || cc == CURLE_FILESIZE_EXCEEDED) {
            snprintf(err, errlen, FS_TR(lang, "The response is over the size limit (%zu bytes).", "La respuesta supera el tamaño máximo (%zu bytes)."), max_len);
        } else if (cc == CURLE_HTTP_RETURNED_ERROR) {
            snprintf(err, errlen, FS_TR(lang, "The download answered HTTP %ld.", "La descarga respondió HTTP %ld."), resp->status);
        } else if (cc == CURLE_WRITE_ERROR && chunk != NULL) {
            snprintf(err, errlen, FS_TR(lang, "Could not write the download to the SD card (curl %d). Is it full or locked?", "No se pudo escribir la descarga en la tarjeta SD (curl %d). ¿Está llena o bloqueada?"), (int)cc);
        } else if (cc == CURLE_ABORTED_BY_CALLBACK) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Cancelled.", "Cancelado."));
        } else if (cc == CURLE_PEER_FAILED_VERIFICATION || cc == CURLE_SSL_CACERT_BADFILE) {
            snprintf(err, errlen,
                     FS_TR(lang, "Secure connection refused (curl %d: %s). Check the console's date and time.",
                           "Conexión segura rechazada (curl %d: %s). Revisa la fecha y hora de la consola."),
                     (int)cc, curl_easy_strerror(cc));
        } else {
            snprintf(err, errlen, FS_TR(lang, "Network error %d: %s", "Error de red %d: %s"), (int)cc, curl_easy_strerror(cc));
        }
        free(body.data);
        free(head.data);
        return false;
    }
    if (body.data == NULL && chunk == NULL) { /* empty body */
        body.data = calloc(1, 1);
    }
    if (body.data == NULL && chunk == NULL) {
        free(head.data);
        snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory for the network.", "Sin memoria para la red."));
        return false;
    }
    resp->body = body.data;
    resp->len = body.len;
    resp->headers = (char *)head.data;
    return true;
}

bool fs_net_get(const char *url, const char *accept, bool gzip, size_t max_len, fs_net_progress progress, void *ctx,
                fs_net_response *resp, fs_lang lang, char *err, size_t errlen)
{
    bool with_token = github_token[0] != '\0' && fs_github_token_url_ok(url);
    bool ok = net_perform(url, accept, with_token, gzip, max_len, progress, ctx, NULL, NULL, resp, lang, err, errlen);
    if (ok && with_token && resp->status == 401) { /* expired, revoked or mistyped: go on without it */
        fs_net_free(resp);
        fs_net_set_github_token(NULL);
        github_token_refused = true;
        ok = net_perform(url, accept, false, gzip, max_len, progress, ctx, NULL, NULL, resp, lang, err, errlen);
    }
    return ok;
}

bool fs_net_download(const char *url, size_t max_len, fs_net_progress progress, void *ctx, fs_net_chunk chunk, void *chunk_ctx,
                     size_t *received, fs_lang lang, char *err, size_t errlen)
{
    fs_net_response resp;
    bool ok = net_perform(url, NULL, false, false, max_len, progress, ctx, chunk, chunk_ctx, &resp, lang, err, errlen);
    if (ok) {
        *received = resp.len; /* the bytes passed to the chunk writer */
    }
    fs_net_free(&resp);
    return ok;
}

void fs_net_free(fs_net_response *resp)
{
    free(resp->body);
    free(resp->headers);
    memset(resp, 0, sizeof(*resp));
}
