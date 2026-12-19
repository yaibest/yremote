/* node_relay.h. Threads: libnpf's (the hooks: queue a message, never block), a writer (the queue to the pipe), a reader
 * (the session process's calls, made on the node: those wait for libnpf's thread, which never waits for us). The
 * queue is bounded: a session process that stops reading is dropped (and the viewers' services ended), so libnpf's
 * thread is never held up by it. */
#include "session/node_relay.h"
#include "base/util.h"
#include "proto/npipe.h"

#include <npf.h>
#include <uv.h>

#include <stdlib.h>
#include <string.h>

#define WQ_ITEMS 4096              /* to the session process: past either bound it is dropped (it stopped reading) */
#define WQ_BYTES (64u << 20)
#define ACTIVE 16                  /* services handed to the session process at once (YR_HOST_CONNS and requests) */
#define OWNED 128                  /* channels and media streams the session process opened (closed when it goes) */

typedef struct wmsg {
    struct wmsg *next;
    size_t len;                    /* the bytes after this header */
} wmsg;

typedef struct {
    yr_ipc *p;
    uv_thread_t reader, writer;
    bool running;
} agent;

struct yr_relay {
    yr_node *node;
    uv_mutex_t lock;               /* everything below */
    uv_cond_t wcv, dcv;            /* the writer's queue; detached */
    agent cur;                     /* the session process attached (cur.p NULL: none) */
    agent old;                     /* one being torn down */
    wmsg *head, *tail;
    size_t nq, qbytes;
    uint32_t active[ACTIVE];       /* services the session process was told of and not ended */
    struct { uint32_t id; bool media; } owned[OWNED];   /* what it opened, not closed yet (an accepted service ends
                                                           with its main channel: closing these ends the viewers') */
    bool closing;
    bool has_pw;
    uint8_t conf[48];              /* salt + key */
    uint64_t events, calls, overflows;
};

/* queues m for the session process attached (any thread; never blocks). false: none, or dropped for a full queue */
static bool queue(yr_relay *r, const yr_np_msg *m) {
    size_t cap = 4 + YR_NP_HEAD + m->len;
    wmsg *w = malloc(sizeof *w + cap);
    if (!w) return false;
    w->next = NULL;
    w->len = yr_np_write(m, (uint8_t *)(w + 1), cap);
    if (!w->len) { free(w); return false; }
    uv_mutex_lock(&r->lock);
    if (!r->cur.p) { uv_mutex_unlock(&r->lock); free(w); return false; }
    if (r->nq >= WQ_ITEMS || r->qbytes + w->len > WQ_BYTES) {
        r->overflows++;
        yr_ipc_shutdown(r->cur.p);   /* (its reader sees the end and detaches it) */
        uv_mutex_unlock(&r->lock);
        free(w);
        return false;
    }
    if (r->tail) r->tail->next = w;
    else r->head = w;
    r->tail = w;
    r->nq++;
    r->qbytes += w->len;
    uv_cond_signal(&r->wcv);
    uv_mutex_unlock(&r->lock);
    return true;
}

static void active_set(yr_relay *r, uint32_t service, bool on) {
    uv_mutex_lock(&r->lock);
    for (int i = 0; i < ACTIVE; i++) {
        if (on && !r->active[i]) { r->active[i] = service; break; }
        if (!on && r->active[i] == service) { r->active[i] = 0; break; }
    }
    uv_mutex_unlock(&r->lock);
}

static void owned_set(yr_relay *r, uint32_t id, bool media, bool on) {
    if (!id) return;
    uv_mutex_lock(&r->lock);
    for (int i = 0; i < OWNED; i++) {
        if (on && !r->owned[i].id) { r->owned[i].id = id; r->owned[i].media = media; break; }
        if (!on && r->owned[i].id == id && r->owned[i].media == media) { r->owned[i].id = 0; break; }
    }
    uv_mutex_unlock(&r->lock);
}

/* ---- the node's hooks (libnpf's thread) ---- */

static void ev(yr_relay *r, uint8_t op, uint32_t a, uint32_t b, uint32_t c, uint8_t f1, const void *data, size_t len) {
    yr_np_msg m = { 0 };
    m.op = op;
    m.a = a;
    m.b = b;
    m.c = c;
    m.f1 = f1;
    m.data = data;
    m.len = len;
    if (queue(r, &m)) {
        uv_mutex_lock(&r->lock);
        r->events++;
        uv_mutex_unlock(&r->lock);
    }
}

static void h_session(void *u, uint32_t session, bool up) { ev(u, YR_NP_EV_SESSION, session, 0, 0, up, NULL, 0); }

static void h_request(void *u, uint32_t session, uint32_t service, const char *body) {
    yr_relay *r = u;
    size_t len = strlen(body);
    if (len > YR_NP_MAX) len = 0;
    active_set(r, service, true);
    yr_np_msg m = { 0 };
    m.op = YR_NP_EV_REQUEST;
    m.a = session;
    m.b = service;
    m.data = (const uint8_t *)body;
    m.len = len;
    if (!queue(r, &m)) {   /* (nobody to serve it: the session process is not up, or was just dropped) */
        active_set(r, service, false);
        yr_node_answer(r->node, service, false, "{\"why\":\"unavailable\"}", 0, 0, NULL);
    }
}

static void h_channel_data(void *u, uint32_t ch, const void *buf, size_t len) {
    if (len <= YR_NP_MAX) ev(u, YR_NP_EV_CHANNEL_DATA, ch, 0, 0, 0, buf, len);
}
static void h_channel_writable(void *u, uint32_t ch) { ev(u, YR_NP_EV_CHANNEL_WRITABLE, ch, 0, 0, 0, NULL, 0); }
static void h_channel_closed(void *u, uint32_t ch) {
    owned_set(u, ch, false, false);
    ev(u, YR_NP_EV_CHANNEL_CLOSED, ch, 0, 0, 0, NULL, 0);
}
static void h_media_frame(void *u, uint32_t media, const void *buf, size_t len, uint32_t no, bool key, uint32_t lost) {
    if (len <= YR_NP_MAX) ev(u, YR_NP_EV_MEDIA_FRAME, media, no, lost, key, buf, len);
}
static void h_media_closed(void *u, uint32_t media) {
    owned_set(u, media, true, false);
    ev(u, YR_NP_EV_MEDIA_CLOSED, media, 0, 0, 0, NULL, 0);
}
static void h_service_end(void *u, uint32_t service) {
    active_set(u, service, false);
    ev(u, YR_NP_EV_SERVICE_END, service, 0, 0, 0, NULL, 0);
}

/* ---- the session process's side ---- */

static void writer_run(void *arg) {
    yr_relay *r = arg;
    uv_mutex_lock(&r->lock);
    yr_ipc *p = r->cur.p;
    for (;;) {
        while (!r->head && r->cur.p == p && !r->closing) uv_cond_wait(&r->wcv, &r->lock);
        if (r->cur.p != p || r->closing) break;
        wmsg *w = r->head;
        r->head = w->next;
        if (!r->head) r->tail = NULL;
        r->nq--;
        r->qbytes -= w->len;
        uv_mutex_unlock(&r->lock);
        int rc = yr_ipc_write(p, w + 1, w->len);
        free(w);
        uv_mutex_lock(&r->lock);
        if (rc != 0) { yr_ipc_shutdown(p); break; }
    }
    uv_mutex_unlock(&r->lock);
}

static void reply(yr_relay *r, uint32_t id, int32_t rc, uint32_t a, uint32_t b, uint8_t f1, const void *data, size_t len) {
    yr_np_msg m = { 0 };
    m.op = YR_NP_REPLY;
    m.id = id;
    m.rc = rc;
    m.a = a;
    m.b = b;
    m.f1 = f1;
    m.data = data;
    m.len = len;
    queue(r, &m);
}

/* one call of the session process, made on the node */
static void serve(yr_relay *r, const yr_np_msg *m) {
    yr_node *n = r->node;
    switch (m->op) {
    case YR_NP_ANSWER: {
        char *body = yr_malloc(m->len + 1);
        if (m->len) memcpy(body, m->data, m->len);
        body[m->len] = 0;
        uint32_t ch = 0;
        int rc = yr_node_answer(n, m->a, m->f1 != 0, body, m->f2, m->f3, &ch);
        free(body);
        if (!m->f1 || rc != NPF_OK) active_set(r, m->a, false);
        else owned_set(r, ch, false, true);   /* (the main channel) */
        reply(r, m->id, rc, ch, 0, 0, NULL, 0);
        break;
    }
    case YR_NP_END: active_set(r, m->a, false); yr_node_end(n, m->a); break;
    case YR_NP_OPEN_MEDIA: {
        yr_stream_opt o = { m->f1, (int)m->d, (int)m->f2 - 1, m->f3 };
        uint32_t media = 0;
        int rc = yr_node_open_media(n, m->a, m->b, (int)m->c, &o, &media);
        if (rc == NPF_OK) owned_set(r, media, true, true);
        reply(r, m->id, rc, media, 0, 0, NULL, 0);
        break;
    }
    case YR_NP_OPEN_CHANNEL: {
        uint32_t ch = 0;
        int rc = yr_node_open_channel(n, m->a, m->b, (int)m->c, m->f1, &ch);
        if (rc == NPF_OK) owned_set(r, ch, false, true);
        reply(r, m->id, rc, ch, 0, 0, NULL, 0);
        break;
    }
    case YR_NP_SEND_FRAME: yr_node_send_frame(n, m->a, m->f1 != 0, m->data, m->len); break;
    case YR_NP_SEND: yr_node_send(n, m->a, m->data, m->len); break;
    case YR_NP_CLOSE_MEDIA: owned_set(r, m->a, true, false); yr_node_close_media(n, m->a); break;
    case YR_NP_CLOSE_CHANNEL: owned_set(r, m->a, false, false); yr_node_close_channel(n, m->a); break;
    case YR_NP_MEDIA_STATS: {
        yr_media_stats s;
        uint8_t d[YR_NP_STATS_LEN];
        bool ok = yr_node_media_stats(n, m->a, &s);
        yr_np_stats_put(d, s.target_bytes_s, s.srtt_ms, s.frames_dropped, s.fec_recovered, s.peer_delay_avg_ms,
                        s.peer_jitter_ms, s.capacity_short);
        reply(r, m->id, ok ? 1 : 0, 0, 0, 0, d, sizeof d);
        break;
    }
    case YR_NP_SESSION: {
        yr_session_info si;
        bool ok = yr_node_session(n, m->a, &si);
        reply(r, m->id, ok ? 1 : 0, (uint32_t)si.path, (uint32_t)(si.rtt_ms + 1), 0, NULL, 0);
        break;
    }
    case YR_NP_SESSION_PEER: {
        char peer[128];
        yr_node_session_peer(n, m->a, peer, sizeof peer);
        reply(r, m->id, 0, 0, 0, 0, peer, strlen(peer));
        break;
    }
    case YR_NP_NUMBER: {
        bool online = false;
        uint64_t num = yr_node_number(n, &online);
        reply(r, m->id, 0, (uint32_t)num, (uint32_t)(num >> 32), online, NULL, 0);
        break;
    }
    default: if (m->id) reply(r, m->id, NPF_EUNAVAIL, 0, 0, 0, NULL, 0); break;   /* (a newer session process) */
    }
}

static void reader_run(void *arg) {
    yr_relay *r = arg;
    uv_mutex_lock(&r->lock);
    yr_ipc *p = r->cur.p;
    uv_mutex_unlock(&r->lock);
    uint8_t head[4];
    uint8_t *buf = NULL;
    size_t cap = 0;
    while (yr_ipc_read(p, head, 4) == 0) {
        uint32_t len;
        if (!yr_np_length(head, &len)) break;
        if (len > cap) {
            uint8_t *nb = realloc(buf, len);
            if (!nb) break;
            buf = nb;
            cap = len;
        }
        yr_np_msg m;
        if (yr_ipc_read(p, buf, len) != 0 || !yr_np_parse(buf, len, &m)) break;
        serve(r, &m);
        uv_mutex_lock(&r->lock);
        r->calls++;
        uv_mutex_unlock(&r->lock);
    }
    free(buf);
    /* the session process went away: its viewers' services end (they reconnect to the next one) */
    uv_mutex_lock(&r->lock);
    uint32_t ended[ACTIVE];
    int ne = 0, no = 0;
    struct { uint32_t id; bool media; } closing[OWNED];
    if (r->cur.p == p) {
        for (int i = 0; i < ACTIVE; i++) if (r->active[i]) { ended[ne++] = r->active[i]; r->active[i] = 0; }
        for (int i = 0; i < OWNED; i++) if (r->owned[i].id) { closing[no].id = r->owned[i].id; closing[no++].media = r->owned[i].media; r->owned[i].id = 0; }
        r->old = r->cur;
        memset(&r->cur, 0, sizeof r->cur);
        for (wmsg *w = r->head; w;) { wmsg *x = w->next; free(w); w = x; }
        r->head = r->tail = NULL;
        r->nq = r->qbytes = 0;
        uv_cond_broadcast(&r->wcv);
        uv_cond_broadcast(&r->dcv);
    }
    uv_mutex_unlock(&r->lock);
    yr_ipc_shutdown(p);
    /* (the streams first, the main channels with them: each viewer sees its service end and asks again) */
    for (int i = 0; i < no; i++) {
        if (closing[i].media) yr_node_close_media(r->node, closing[i].id);
        else yr_node_close_channel(r->node, closing[i].id);
    }
    for (int i = 0; i < ne; i++) yr_node_end(r->node, ended[i]);   /* (requests not answered yet) */
}

/* the session process torn down earlier: its threads joined, its pipe closed (not on its own threads) */
static void reap(yr_relay *r) {
    uv_mutex_lock(&r->lock);
    agent a = r->old;
    memset(&r->old, 0, sizeof r->old);
    uv_mutex_unlock(&r->lock);
    if (!a.running) return;
    uv_thread_join(&a.reader);
    uv_thread_join(&a.writer);
    yr_ipc_close(a.p);
}

static void detach_now(yr_relay *r) {
    uv_mutex_lock(&r->lock);
    yr_ipc *p = r->cur.p;
    uv_mutex_unlock(&r->lock);
    if (p) {
        yr_ipc_shutdown(p);
        yr_relay_wait_detached(r, 5000);
    }
    reap(r);
}

void yr_relay_attach(yr_relay *r, yr_ipc *p) {
    detach_now(r);
    uv_mutex_lock(&r->lock);
    r->cur.p = p;
    r->cur.running = true;
    bool has = r->has_pw;
    uint8_t conf[48];
    memcpy(conf, r->conf, sizeof conf);
    uv_mutex_unlock(&r->lock);
    yr_np_msg m = { 0 };   /* (first: before any hook) */
    m.op = YR_NP_EV_CONF;
    m.f1 = has;
    m.data = has ? conf : NULL;
    m.len = has ? sizeof conf : 0;
    queue(r, &m);
    uv_thread_create(&r->cur.writer, writer_run, r);
    uv_thread_create(&r->cur.reader, reader_run, r);
}

bool yr_relay_wait_detached(yr_relay *r, int ms) {
    uv_mutex_lock(&r->lock);
    uint64_t deadline = uv_hrtime() + (uint64_t)ms * 1000000u;
    while (r->cur.p) {
        uint64_t now = uv_hrtime();
        if (now >= deadline || uv_cond_timedwait(&r->dcv, &r->lock, deadline - now) == UV_ETIMEDOUT) break;
    }
    bool none = !r->cur.p;
    uv_mutex_unlock(&r->lock);
    if (none) reap(r);
    return none;
}

yr_relay *yr_relay_open(const yr_node_cfg *c, char *err, size_t errcap) {
    yr_relay *r = yr_calloc(1, sizeof *r);
    uv_mutex_init(&r->lock);
    uv_cond_init(&r->wcv);
    uv_cond_init(&r->dcv);
    static const yr_node_hooks hooks = { h_session, h_request, NULL, NULL, h_channel_data, h_channel_writable,
                                         h_channel_closed, NULL, h_media_frame, h_media_closed, h_service_end };
    yr_node_cfg nc = *c;
    nc.host = true;
    nc.pipe = NULL;
    nc.hooks = &hooks;
    nc.u = r;
    r->node = yr_node_open(&nc, err, errcap);
    if (!r->node) {
        uv_cond_destroy(&r->dcv);
        uv_cond_destroy(&r->wcv);
        uv_mutex_destroy(&r->lock);
        free(r);
        return NULL;
    }
    return r;
}

void yr_relay_set_conf(yr_relay *r, bool has_pw, const uint8_t salt[16], const uint8_t key[32]) {
    uv_mutex_lock(&r->lock);
    r->has_pw = has_pw;
    if (has_pw) { memcpy(r->conf, salt, 16); memcpy(r->conf + 16, key, 32); }
    uv_mutex_unlock(&r->lock);
}

void yr_relay_stats_get(yr_relay *r, yr_relay_stats *s) {
    uv_mutex_lock(&r->lock);
    s->events = r->events;
    s->calls = r->calls;
    s->overflows = r->overflows;
    s->attached = r->cur.p != NULL;
    uv_mutex_unlock(&r->lock);
}

yr_node *yr_relay_node(yr_relay *r) { return r->node; }

void yr_relay_close(yr_relay *r) {
    if (!r) return;
    detach_now(r);
    uv_mutex_lock(&r->lock);
    r->closing = true;
    uv_mutex_unlock(&r->lock);
    yr_node_close(r->node);   /* (after: no hook queues anything once the node is gone) */
    uv_cond_destroy(&r->dcv);
    uv_cond_destroy(&r->wcv);
    uv_mutex_destroy(&r->lock);
    free(r);
}
