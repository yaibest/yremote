/* The session process (service.h): the host engine with the service's pipe for a node, the screen for a source; the
 * viewers' input injected here, the clipboard and the pointer's kind watched here (this session's). */
#include "service/service.h"
#include "service/conf.h"
#include "base/util.h"
#include "host/host.h"
#include "host/source.h"
#include "os/clipboard.h"
#include "os/cursor.h"
#include "os/inject.h"
#include "os/net.h"
#include "os/time.h"
#include "proto/msg.h"

#include <uv.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    uv_mutex_t lock;
    char *clip_in;                /* the viewers' clipboard text, for the main loop to set */
    size_t clip_len;
} G;

static unsigned agent_decide(void *u, const yr_hello *h, const char *peer) {
    (void)u; (void)h;
    /* unattended (security.md): the access password decides (host.c checks it before this); without one nobody is
     * there to say yes */
    if (getenv("YREMOTE_AUTO_ALLOW")) return YR_PERM_VIEW | YR_PERM_CONTROL | YR_PERM_CLIP | YR_PERM_FILE | YR_PERM_AUDIO;   /* (tests only) */
    fprintf(stderr, "yremote agent: %s refused: no access password set (unattended)\n", peer);
    return 0;
}

static void agent_inject(void *u, const yr_input *e) {
    (void)u;
    yr_inj j;
    memset(&j, 0, sizeof j);
    j.display = e->display;
    switch (e->type) {
    case YR_IN_MOVE: j.kind = YR_INJ_MOVE; j.x = e->x; j.y = e->y; break;
    case YR_IN_BUTTON: j.kind = YR_INJ_BUTTON; j.button = e->button; j.down = e->down; break;
    case YR_IN_WHEEL: j.kind = YR_INJ_WHEEL; j.dx = e->dx; j.dy = e->dy; j.precise = e->precise; break;
    case YR_IN_KEY: j.kind = YR_INJ_KEY; j.usage = e->usage; j.down = e->down; break;
    case YR_IN_TEXT: j.kind = YR_INJ_TEXT; j.text = e->text; j.len = (int)e->text_len; break;
    case YR_IN_RELEASE_ALL: yr_inject_release_all(); return;
    default: return;
    }
    yr_inject(&j);
}

static void agent_viewers(void *u, int n) {
    (void)u;
    if (!n) yr_inject_release_all();
}

static void agent_clip(void *u, const char *text, size_t len) {
    (void)u;
    uv_mutex_lock(&G.lock);
    free(G.clip_in);
    G.clip_in = yr_strndup(text, len);
    G.clip_len = len;
    uv_mutex_unlock(&G.lock);
}

int yr_agent_run(const char *dir, const char *pipe, yr_source *src) {
    uv_mutex_init(&G.lock);
    yr_conf c;
    /* (macOS: a LaunchAgent runs as the person and cannot read root's folder: the settings come over the pipe) */
    bool readable = yr_conf_load(dir, &c);
    yr_host_cfg hc;
    memset(&hc, 0, sizeof hc);
    hc.node.pipe = pipe;
    hc.node.pipe_hold = true;   /* (no request before the password is in: yr_node_pipe_release below) */
    static char name[128];
    yr_host_name(name, sizeof name);
    hc.name = name;
    hc.source = src ? src : yr_source_screen();
    hc.hooks.decide = agent_decide;
    hc.hooks.inject = agent_inject;
    hc.hooks.viewers = agent_viewers;
    hc.hooks.clip = agent_clip;
    hc.has_password = c.has_pw;
    memcpy(hc.pw_salt, c.pw_salt, sizeof hc.pw_salt);
    memcpy(hc.pw_key, c.pw_key, sizeof hc.pw_key);
    hc.log_path = readable ? c.log_path : NULL;
    hc.fec = 1;
    char err[256] = "";
    yr_host *h = yr_host_open(&hc, err, sizeof err);
    if (!h) {
        fprintf(stderr, "yremote agent: %s\n", err);
        if (!src) yr_source_free(hc.source);
        yr_conf_free(&c);
        return 1;
    }
    bool has = false;
    uint8_t salt[16], key[32];
    if (yr_node_pipe_conf(yr_host_node(h), &has, salt, key)) yr_host_set_access(h, has, salt, key);   /* (the service's) */
    else if (!readable) fprintf(stderr, "yremote agent: no settings from the service, none readable: unattended refused\n");
    yr_node_pipe_release(yr_host_node(h));
    int64_t seen = yr_clip_count(), ours = seen;
    int kind = -1;
    uint64_t last_clip = 0;
    while (!yr_node_lost(yr_host_node(h)) && !yr_service_stopping()) {
        yr_sleep_us(100000);
        int k = yr_cursor_kind();
        if (k != kind) { kind = k; yr_host_cursor(h, k); }
        uv_mutex_lock(&G.lock);
        char *in = G.clip_in;
        size_t in_len = G.clip_len;
        G.clip_in = NULL;
        uv_mutex_unlock(&G.lock);
        if (in) { ours = seen = yr_clip_set_text(in, in_len); free(in); }
        uint64_t now = yr_now_us();
        if (now - last_clip >= 500000u) {
            last_clip = now;
            int64_t n = yr_clip_count();
            if (n != seen) {
                seen = n;
                static char text[YR_CLIP_INLINE + 1];
                int len = n != ours ? yr_clip_text(text, sizeof text) : -1;
                if (len > 0) yr_host_clip(h, text, (size_t)len);
            }
        }
    }
    /* (the service stops: an update, a restart, the computer shutting down; the viewers are asked to come back) */
    if (yr_service_stopping()) yr_host_set_bye(h, YR_BYE_UPDATE);
    yr_host_close(h);
    if (!src) yr_source_free(hc.source);
    yr_conf_free(&c);
    free(G.clip_in);
    return 0;
}
