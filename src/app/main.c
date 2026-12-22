/* YRemote: the app (docs/design/app.md). One main window: a sidebar (this computer, the connections, connecting) and
 * a content page (the connected computer's picture, or the empty page). This computer takes connections in the
 * temporary mode (the program itself is the host: docs/design/host.md) behind a prompt for each one.
 *
 * Connecting: "address:port" + key (direct), or a number + a code when a platform config is at
 * ~/.yremote/platform.json (YREMOTE_DATA_DIR over ~/.yremote). */
#include "yremote/base/yrutil.h"
#include "yremote/host/host.h"
#include "yremote/host/source.h"
#include "yremote/os/clipboard.h"
#include "yremote/os/cursor.h"
#include "yremote/os/font.h"
#include "yremote/os/files.h"
#include "yremote/os/inject.h"
#include "yremote/os/net.h"
#include "yremote/os/time.h"
#include "yremote/os/desk.h"
#include "yremote/session/auth.h"
#include "yremote/proto/policy.h"
#include "yremote/service/conf.h"
#include "yremote/service/service.h"
#include "yremote/os/spawn.h"
#include "yremote/os/svc.h"
#include "yremote/os/admin.h"
#include "yremote/os/keygrab.h"
#include "app/app.h"
#include "app/ident.h"
#include "yremote/os/capture.h"
#include "yremote/os/fetch.h"
#include "yremote/proto/lists.h"
#include "yremote/proto/platform.h"
#include "yremote/proto/recent.h"
#include "yremote/ui/remote_view.h"
#include "app/strings.h"
#include "yremote/viewer/viewer.h"

#include <cui/cui.h>
#include <cui/cui_app.h>
#include <cui/cui_render.h>
#include <ykit/look.h>
#include <ykit/metrics.h>
#include <uv.h>

#include <signal.h>
#ifdef _WIN32
#include <io.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>   /* (after ykit's headers: its structs have a field named small, a windows.h macro) */
#undef small
#else
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* a file line from the files engine's thread (session/xfer.h), for the UI thread to show */
static int file_pct(const yr_xfer_ev *e) {
    if (e->kind != YR_XFER_SENDING && e->kind != YR_XFER_RECEIVING) return -1;
    return e->total ? (int)(e->done * 100 / e->total) : 0;
}

static void file_text(char *out, size_t cap, const yr_xfer_ev *e) {
    const char *n = e->name ? e->name : "";
    switch (e->kind) {
    case YR_XFER_SENDING:
    case YR_XFER_RECEIVING:
        SF(out, cap, STR_file_sending, KIT_TS("name", n), KIT_TN("percent", e->total ? (int)(e->done * 100 / e->total) : 0));
        break;
    case YR_XFER_SENT: SF(out, cap, STR_file_sent, KIT_TS("name", n)); break;
    case YR_XFER_RECEIVED: SF(out, cap, STR_file_received, KIT_TS("name", n)); break;
    default: SF(out, cap, STR_file_failed, KIT_TS("name", n), KIT_TS("why", e->why)); break;
    }
}

/* the clipboard (input.md "剪贴板"): text that came from the other side waits here for the UI thread to set it */
static struct {
    uv_mutex_t lock;
    char *pending;
    size_t pending_len;
    int64_t ours;                   /* the count after our own set: not sent back */
    int64_t seen;
    uint64_t last_poll;
    /* images and copied files (over the files channel, flags YR_FILE_CLIP_*): what came, for the UI thread to set */
    char *image_path;               /* a PNG received: put on the clipboard, then removed */
    char *files[YR_CLIP_FILES_MAX]; /* copied files received, the batch so far */
    int nfiles;
    bool files_done;                /* the batch's last came: put on the clipboard */
    int out_n;                      /* (the UI thread's) the images sent: their file names */
} CLIP;

#define CLIP_FILES_AUTO (20u << 20)    /* copied files sent by themselves up to this much in all (decisions A4: bigger ones not) */

/* a file event that is the clipboard's (any thread): kept for the UI thread; true when it was one */
void app_copy_text(const char *text) {
    CLIP.ours = CLIP.seen = yr_clip_set_text(text, strlen(text));
}

static bool clip_file_came(const yr_xfer_ev *e) {
    if (!(e->flags & (YR_FILE_CLIP_IMAGE | YR_FILE_CLIP_FILES))) return false;
    if (e->kind != YR_XFER_RECEIVED || e->out || !e->path) return true;
    uv_mutex_lock(&CLIP.lock);
    if (e->flags & YR_FILE_CLIP_IMAGE) { free(CLIP.image_path); CLIP.image_path = yb_strndup(e->path, strlen(e->path)); }
    else {
        if (CLIP.files_done) {   /* (a new batch) */
            for (int i = 0; i < CLIP.nfiles; i++) free(CLIP.files[i]);
            CLIP.nfiles = 0;
            CLIP.files_done = false;
        }
        if (CLIP.nfiles < YR_CLIP_FILES_MAX) CLIP.files[CLIP.nfiles++] = yb_strndup(e->path, strlen(e->path));
        if (e->flags & YR_FILE_CLIP_LAST) CLIP.files_done = true;
    }
    uv_mutex_unlock(&CLIP.lock);
    yb_wake_ui();
    return true;
}


static void clip_came(void *u, const char *text, size_t len) {
    (void)u;
    uv_mutex_lock(&CLIP.lock);
    free(CLIP.pending);
    CLIP.pending = yb_strndup(text, len);
    CLIP.pending_len = len;
    uv_mutex_unlock(&CLIP.lock);
    yb_wake_ui();
}

yr_app A;

/* this computer's clipboard has copied files or an image: sent as such to the computer in front and the viewers */
static bool clip_send_files_or_image(void) {
    char *paths[YR_CLIP_FILES_MAX];
    int n = yr_clip_files(paths, YR_CLIP_FILES_MAX);
    bool front = A.front >= 0 && A.conns[A.front].used && A.conns[A.front].v && A.conns[A.front].view.control;
    if (n > 0) {
        unsigned long long total = 0;
        for (int i = 0; i < n; i++) { long long s = yr_file_size(paths[i]); total += s > 0 ? (unsigned long long)s : 0; }
        bool all_files = true;
        for (int i = 0; i < n; i++) all_files &= yr_file_size(paths[i]) >= 0;   /* (folders: not yet) */
        if (total <= CLIP_FILES_AUTO && all_files)
            for (int i = 0; i < n; i++) {
                uint16_t fl = YR_FILE_CLIP_FILES | (i == n - 1 ? YR_FILE_CLIP_LAST : 0);
                if (A.host) yr_host_send_clip(A.host, paths[i], fl);
                if (front) yr_viewer_send_clip(A.conns[A.front].v, paths[i], fl);
            }
        for (int i = 0; i < n; i++) free(paths[i]);
        return true;
    }
    uint8_t *png = NULL;
    size_t len = yr_clip_image(&png);
    if (!len) return false;
    char dir[1100], p[1200];   /* (the image as a file for the files engine: a few kept, the oldest written over) */
    yb_snprintf(dir, sizeof dir, "%s/clipboard-out", A.dir);
    yr_mkdir(dir);
    yb_snprintf(p, sizeof p, "%s/clipboard-%d.png", dir, CLIP.out_n++ % 4);
    FILE *f = yr_fopen(p, "wb");
    bool ok = f && fwrite(png, 1, len, f) == len;
    if (f) ok = fclose(f) == 0 && ok;
    free(png);
    if (ok) {
        if (A.host) yr_host_send_clip(A.host, p, YR_FILE_CLIP_IMAGE);
        if (front) yr_viewer_send_clip(A.conns[A.front].v, p, YR_FILE_CLIP_IMAGE);
    }
    return true;
}

/* the UI thread: what came in put on the clipboard */
static void clip_apply_files_and_image(void) {
    uv_mutex_lock(&CLIP.lock);
    char *img = CLIP.image_path;
    CLIP.image_path = NULL;
    const char *files[YR_CLIP_FILES_MAX];
    int nf = 0;
    if (CLIP.files_done && CLIP.nfiles) {
        for (int i = 0; i < CLIP.nfiles; i++) files[nf++] = CLIP.files[i];
        CLIP.nfiles = 0;   /* (the strings freed below) */
        CLIP.files_done = false;
    }
    uv_mutex_unlock(&CLIP.lock);
    if (img) {
        FILE *f = yr_fopen(img, "rb");
        long long sz = yr_file_size(img);
        if (f && A.clip_on && sz > 0 && sz <= (long long)YR_CLIP_IMAGE_MAX) {
            uint8_t *b = yb_malloc((size_t)sz);
            if (fread(b, 1, (size_t)sz, f) == (size_t)sz) CLIP.ours = CLIP.seen = yr_clip_set_image(b, (size_t)sz);
            free(b);
        }
        if (f) fclose(f);
        yr_remove(img);   /* (an image is not kept as a file) */
        free(img);
    }
    if (nf) {
        if (A.clip_on) CLIP.ours = CLIP.seen = yr_clip_set_files(files, nf);
        for (int i = 0; i < nf; i++) free((char *)files[i]);
    }
}

/* ---- the data folder, the key ---- */

static void key_make(void);
static long file_get(const char *name, char *out, size_t cap);
static bool file_put(const char *name, const char *text, bool secret);

/* the platform's name and id for the page, from A.platform */
static void plat_meta(void) {
    A.plat_name[0] = A.plat_id[0] = 0;
    A.plat_has_cred = false;
    uv_mutex_lock(&A.prompt_lock);   /* (the worker's account node: its own copy of the config) */
    free(A.W.plat_copy);
    A.W.plat_copy = A.platform && A.platform_len ? yb_strndup(A.platform, A.platform_len) : NULL;
    A.W.plat_gen++;
    A.W.acct = 0;
    A.W.ndevices = 0;
    A.W.devices_us = 0;
    A.W.list_seq++;   /* (a reply still coming for the old platform: dropped) */
    A.W.page_next[0] = 0;
    A.W.acct_login[0] = 0;
    uv_mutex_unlock(&A.prompt_lock);
    if (!A.platform || !A.platform_len) return;
    yr_platform p;
    const char *why = NULL;
    if (!yr_platform_parse(A.platform, A.platform_len, &p, &why)) return;
    yb_snprintf(A.plat_name, sizeof A.plat_name, "%s", p.name);
    yb_snprintf(A.plat_id, sizeof A.plat_id, "%s", p.id);
    A.plat_has_cred = p.model_cred[0] != 0;
    yr_platform_free(&p);
}

static void lists_save(void) {   /* (under A.prompt_lock or on the UI thread before libnpf runs) */
    static char json[YR_LIST_FILE_MAX];
    size_t n = yr_trust_json(A.trusted, A.ntrusted, json, sizeof json);
    if (n) file_put("trusted.json", json, false);
    n = yr_saved_json(A.saved, A.nsaved, json, sizeof json);
    if (n) file_put("saved.json", json, true);
}

static void data_dir(void) {
    const char *d = getenv("YREMOTE_DATA_DIR");
    if (d && *d) yb_snprintf(A.dir, sizeof A.dir, "%s", d);
    else yb_snprintf(A.dir, sizeof A.dir, "%s/.yremote", getenv("HOME") ? getenv("HOME") : getenv("USERPROFILE") ? getenv("USERPROFILE") : ".");
    yr_mkdir(A.dir);
    char p[1100];
    yb_snprintf(p, sizeof p, "%s/platform.json", A.dir);
    FILE *f = yr_fopen(p, "rb");
    if (f) {
        A.platform = yb_malloc(65537);
        A.platform_len = fread(A.platform, 1, 65536, f);
        A.platform[A.platform_len] = 0;
        fclose(f);
    }
    /* this computer's direct key: made once, kept (0600) */
    yb_snprintf(p, sizeof p, "%s/direct-key", A.dir);
    f = yr_fopen(p, "rb");
    if (f) {
        size_t n = fread(A.key, 1, sizeof A.key - 1, f);
        A.key[n] = 0;
        fclose(f);
    }
    yb_snprintf(A.log_path, sizeof A.log_path, "%s/sessions.log", A.dir);
    yb_snprintf(p, sizeof p, "%s/access", A.dir);
    f = yr_fopen(p, "rb");
    if (f) {
        char hex[2 * (YR_SALT + YR_PWKEY) + 2] = "";
        size_t n = fread(hex, 1, sizeof hex - 1, f);
        fclose(f);
        A.has_pw = n >= 2 * (YR_SALT + YR_PWKEY) && yr_hex_get(hex, 2 * YR_SALT, A.pw_salt, YR_SALT) &&
                   yr_hex_get(hex + 2 * YR_SALT, 2 * YR_PWKEY, A.pw_key, YR_PWKEY);
    }
    if (strlen(A.key) < 12) key_make();
    plat_meta();
    {
        static char lj[YR_LIST_FILE_MAX + 1];
        long ln = file_get("trusted.json", lj, sizeof lj);
        if (ln > 0) yr_trust_parse(lj, (size_t)ln, A.trusted, TRUST_MAX, &A.ntrusted);
        ln = file_get("saved.json", lj, sizeof lj);
        if (ln > 0) yr_saved_parse(lj, (size_t)ln, A.saved, SAVED_MAX, &A.nsaved);
        memset(lj, 0, sizeof lj);
    }
    {   /* the key mapping (its parser takes any bytes: fuzz_keymap) */
        static char km[YR_KEYMAP_FILE_MAX + 1];
        yr_keymap_init(&A.keymap);
        long kn = file_get("keymap.txt", km, sizeof km);
        if (kn > 0) yr_keymap_parse(km, (size_t)kn, &A.keymap);
    }
    static char json[YR_RECENT_FILE_MAX + 1];
    long n = file_get("recent.json", json, sizeof json);
    if (n > 0) yr_recent_parse(json, (size_t)n, &A.recent);
    static char cj[CARDS_FILE_MAX + 1];
    n = file_get("devices.json", cj, sizeof cj);
    if (n > 0) yr_cards_parse(cj, (size_t)n, &A.cards);
}

/* ---- this computer as the host ---- */

static unsigned host_decide(void *u, const yr_hello *h, const char *peer) {
    (void)u;
    if (getenv("YREMOTE_AUTO_ALLOW")) return YR_PERM_VIEW | YR_PERM_CONTROL;   /* (tests only: no prompt) */
    uv_mutex_lock(&A.prompt_lock);
    while (A.prompt_open) uv_cond_wait(&A.prompt_cv, &A.prompt_lock);   /* (one prompt at a time) */
    A.prompt_open = true;
    A.prompt_done = false;
    A.prompt_answer = 0;
    bool known = peer && peer[0] && strcmp(peer, "-");   /* (the address it came from: "-" when the node does not know) */
    yb_snprintf(A.prompt_who, sizeof A.prompt_who, "%s%s%s", h->name[0] ? h->name : known ? peer : "?",
                h->name[0] && known ? " · " : "", h->name[0] && known ? peer : "");
    yb_snprintf(A.prompt_peer, sizeof A.prompt_peer, "%s", known && !strchr(peer, ':') ? peer : "");   /* (a key or number; not an address) */
    yb_wake_ui();
    uint64_t until = yr_now_us() + (uint64_t)PROMPT_S * 1000000u;
    while (!A.prompt_done && yr_now_us() < until) uv_cond_timedwait(&A.prompt_cv, &A.prompt_lock, 250000000ull);
    unsigned grant = A.prompt_done ? A.prompt_answer : 0;
    A.prompt_open = false;
    uv_cond_broadcast(&A.prompt_cv);
    uv_mutex_unlock(&A.prompt_lock);
    yb_wake_ui();
    return grant;
}

/* a device the person said not to ask about again (plans/08 Y5): what it was given then */
static unsigned host_trusted(void *u, const char *peer) {
    (void)u;
    if (!peer || !peer[0] || !strcmp(peer, "-") || strchr(peer, ':')) return 0;   /* (a direct connection: no key to trust) */
    unsigned perms = 0;
    uv_mutex_lock(&A.prompt_lock);
    for (int i = 0; i < A.ntrusted && !perms; i++) if (!strcmp(A.trusted[i].peer, peer)) perms = A.trusted[i].perms | YR_PERM_VIEW;
    uv_mutex_unlock(&A.prompt_lock);
    return perms;
}

static void host_file(void *u, const yr_xfer_ev *e) {
    (void)u;
    if (clip_file_came(e) && (e->flags & YR_FILE_CLIP_IMAGE)) return;   /* (an image: no file line) */
    uv_mutex_lock(&A.prompt_lock);
    file_text(A.host_file, sizeof A.host_file, e);
    uv_mutex_unlock(&A.prompt_lock);
    yb_wake_ui();
}

static void host_viewers(void *u, int n) {
    (void)u;
    uv_mutex_lock(&A.prompt_lock);
    A.viewers = n;
    uv_mutex_unlock(&A.prompt_lock);
    if (!n) yr_inject_release_all();   /* (the last viewer gone: nothing it pressed stays down) */
    yb_wake_ui();
}

/* a viewer's input (granted control: host.c checks), as the system's events */
static void host_inject(void *u, const yr_input *e) {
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

void app_hosting_set(bool on) {
    if (on && !A.host) {
        yr_host_cfg c;
        memset(&c, 0, sizeof c);
        static char ndir[1100], name[128];
        /* on a platform: its own identity folder (the number is that platform's); also direct, as before */
        if (A.plat_has_cred && A.plat_id[0]) {
            yb_snprintf(ndir, sizeof ndir, "%s/host-%s", A.dir, A.plat_id);
            c.node.platform_json = A.platform;
            c.node.platform_len = A.platform_len;
        } else yb_snprintf(ndir, sizeof ndir, "%s/host-npf", A.dir);
        static uint8_t psk[32];
        yr_node_psk_from(A.key, psk);
        c.node.data_dir = ndir;
        c.node.direct_port = getenv("YREMOTE_DIRECT_PORT") ? (uint16_t)atoi(getenv("YREMOTE_DIRECT_PORT")) : YR_DIRECT_PORT;   /* (tests: beside a YRemote running here) */
        c.node.psk = psk;
        c.node.app_name = "yremote";
        yr_host_name(name, sizeof name);
        c.name = name;
        if (!A.source) A.source = getenv("YREMOTE_TEST_SOURCE") ? yr_source_test() : yr_source_screen();   /* (tests: no screen) */
        c.source = A.source;
        c.hooks.decide = host_decide;
        c.hooks.trusted = host_trusted;
        c.trust_owner = true;
        c.screen_check = !getenv("YREMOTE_TEST_NO_SCREEN_CHECK");   /* (tests: a viewer let in without the permission) */
        c.hooks.viewers = host_viewers;
        c.hooks.inject = host_inject;
        c.hooks.clip = clip_came;
        c.hooks.file = host_file;
        c.has_password = A.has_pw;
        memcpy(c.pw_salt, A.pw_salt, sizeof c.pw_salt);
        memcpy(c.pw_key, A.pw_key, sizeof c.pw_key);
        c.log_path = A.log_path;
        yr_inject_allowed(!getenv("YREMOTE_TEST_NO_ASK"));   /* (macOS: Accessibility, asked once; viewing works without it) */
        c.fec = 1;
        yr_host *h = yr_host_open(&c, A.host_err, sizeof A.host_err);
        uv_mutex_lock(&A.host_lock);
        A.host = h;
        uv_mutex_unlock(&A.host_lock);
        if (A.host) A.host_err[0] = 0;
        if (A.host && c.node.platform_json) app_code_renew();   /* (a temporary code for each start: plans/08 Y2) */
        yr_local_ipv4(A.ip, sizeof A.ip);
    } else if (!on && A.host) {
        uv_mutex_lock(&A.host_lock);   /* (the worker reads its node meanwhile) */
        yr_host *h = A.host;
        A.host = NULL;
        uv_mutex_unlock(&A.host_lock);
        yr_host_close(h);
    }
    A.hosting = A.host != NULL;
}

/* ---- connecting ---- */

static void conn_picture(void *u, yr_vpic *pic, const yr_pic_meta *m) {
    conn_ui *c = u;
    yr_remote_view_put(&c->view, pic, m);
}

static void conn_welcome(void *u, const yr_welcome *w) {
    conn_ui *c = u;
    c->view.control = (w->grant & YR_PERM_CONTROL) != 0;
    c->codec = w->codec;
    c->chroma = w->chroma;
    c->view.host_os = w->os;   /* (the key mapping's "auto": a byte, read by the UI thread) */
    uv_mutex_lock(&A.prompt_lock);   /* (the UI reads the name: libnpf's thread writes it once) */
    if (w->name[0]) yb_snprintf(c->name, sizeof c->name, "%s", w->name);
    uv_mutex_unlock(&A.prompt_lock);
    yb_wake_ui();
}

static void conn_file(void *u, const yr_xfer_ev *e) {
    conn_ui *c = u;
    if (clip_file_came(e) && (e->flags & YR_FILE_CLIP_IMAGE)) return;
    uv_mutex_lock(&A.prompt_lock);
    file_text(c->file_line, sizeof c->file_line, e);
    c->file_pct = file_pct(e);
    uv_mutex_unlock(&A.prompt_lock);
    yb_wake_ui();
}

static void conn_displays(void *u) { (void)u; yb_wake_ui(); }   /* (the toolbar's display menu follows) */

static void conn_cursor(void *u, int kind) {
    conn_ui *c = u;
    c->view.cursor_kind = kind;
    yb_wake_ui();
}

static void conn_state(void *u, int st, const char *why) {
    conn_ui *c = u;
    c->state = st;   /* (an int: read by the UI, written here: a torn read shows an old state for a frame) */
    if (st == YR_VS_LIVE) c->was_live = true;
    yb_snprintf(c->why, sizeof c->why, "%s", why ? why : "");
    yb_wake_ui();
}

/* a key here (CUI's key hook, or the grab: os/keygrab.h, the system's shortcuts too): the settings recording a pair,
 * else the computer in front while its picture has the focus */
static bool app_key(int code, bool down, int mods) {
    if (A.km_capture) {   /* (the settings' "record": the key to change, then what it is sent as; every key taken) */
        uint16_t u = yr_remote_view_usage(code);
        if (down && u) {
            if (A.km_capture == 1) { A.km_from = u; A.km_capture = 2; }
            else { if (yr_keymap_add(&A.keymap, A.km_from, u)) app_keymap_save(); A.km_capture = 0; }
            yb_wake_ui();
        }
        return true;
    }
    /* (Control-Option-Command, all three down: the keys come back here; input.md "快捷键直通") */
    if ((mods & (CUI_MOD_CTRL | CUI_MOD_ALT | CUI_MOD_SUPER)) == (CUI_MOD_CTRL | CUI_MOD_ALT | CUI_MOD_SUPER) && down) {
        if (A.front >= 0 && A.conns[A.front].used && A.conns[A.front].view.focused) {
            A.conns[A.front].view.focused = false;
            yr_remote_view_release(&A.conns[A.front].view);
            return true;
        }
    }
    if (A.front < 0 || !A.conns[A.front].used) return false;
    return yr_remote_view_key(&A.conns[A.front].view, code, down);
}

static bool on_key(void *u, int code, bool down, int mods) { (void)u; return app_key(code, down, mods); }
static bool on_grab(void *u, int code, bool down, int mods) { (void)u; return app_key(code, down, mods); }

void app_keymap_save(void) {
    char t[YR_KEYMAP_FILE_MAX];
    size_t n = yr_keymap_write(&A.keymap, t, sizeof t);
    if (n) file_put("keymap.txt", t, false);
}

/* each frame: the grab on while the front computer's picture has the keys (or the settings record a pair); macOS:
 * started once Accessibility is there (asked on the page) */
static void keygrab_follow(void) {
    static double tried;
    double now = (double)yr_now_us() / 1e6;
    if (!A.keygrab && now - tried > 3) { tried = now; A.keygrab = yr_keygrab_start(cui_app_native_window(A.app), on_grab, NULL); }
    bool want = A.km_capture != 0;
    if (A.front >= 0 && A.conns[A.front].used) {
        const yr_remote_view *v = &A.conns[A.front].view;
        want = want || (v->focused && v->control && !v->view_only);
    }
    yr_keygrab_set(want);
}

void app_front_set(int i) {
    if (A.front >= 0 && A.front != i && A.conns[A.front].used && A.conns[A.front].view.focused) {
        A.conns[A.front].view.focused = false;
        yr_remote_view_release(&A.conns[A.front].view);
    }
    for (int k = 0; k < CONNS_MAX; k++) {
        if (!A.conns[k].used || !A.conns[k].v) continue;
        yr_viewer_pause(A.conns[k].v, k != i);   /* (not in front: paused, its display kept; app.md "同时连多台") */
    }
    A.front = i;
}

static char conn_dir[CONNS_MAX][1100], conn_host[CONNS_MAX][128], conn_access[CONNS_MAX][128];   /* (a slot's: its cfg points at them) */
static uint8_t conn_psk[CONNS_MAX][32];

void app_connect(void) {
    int slot = -1;
    for (int i = 0; i < CONNS_MAX && slot < 0; i++) if (!A.conns[i].used) slot = i;
    if (slot < 0 || !A.target[0]) return;
    conn_ui *c = &A.conns[slot];
    memset(c, 0, sizeof *c);
    yr_remote_view_init(&c->view);
    c->view.keymap = &A.keymap;
    c->used = true;
    yb_snprintf(c->name, sizeof c->name, "%s", A.target);
    yb_snprintf(c->target, sizeof c->target, "%s", A.target);
    c->file_pct = -1;
    yr_viewer_cfg vc;
    memset(&vc, 0, sizeof vc);
    char tname[128];   /* (the target as a folder's name: what is not a letter, a digit, '.' or '-' becomes '_') */
    yb_snprintf(tname, sizeof tname, "%s", A.target);
    for (char *q = tname; *q; q++) if (!((*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || *q == '.' || *q == '-')) *q = '_';
    yb_snprintf(conn_dir[slot], sizeof conn_dir[slot], "%s/view-%s", A.dir, tname);
    vc.node.data_dir = conn_dir[slot];
    vc.node.relays_only = getenv("YREMOTE_RELAYS_ONLY") != NULL;   /* (tests: the relay's path, never punched) */
    vc.node.app_name = "yremote";
    char *colon = strrchr(A.target, ':');
    if (colon) {   /* direct: address:port + key */
        yb_snprintf(conn_host[slot], sizeof conn_host[slot], "%.*s", (int)(colon - A.target), A.target);
        vc.direct_host = conn_host[slot];
        vc.direct_port = (uint16_t)atoi(colon + 1);
        yr_node_psk_from(A.secret, conn_psk[slot]);
        vc.psk = conn_psk[slot];
    } else {       /* the platform: a number + a code */
        vc.node.platform_json = A.platform;
        vc.node.platform_len = A.platform_len;
        vc.number = strtoull(A.target, NULL, 10);
        vc.password = A.secret;
    }
    static char me[128];
    yr_host_name(me, sizeof me);
    vc.name = me;
    const char *saved = A.access[0] ? NULL : app_saved_pw(A.target);
    yb_snprintf(conn_access[slot], sizeof conn_access[slot], "%s", A.access[0] ? A.access : saved ? saved : "");
    if (A.remember && A.access[0]) yb_snprintf(c->save_pw, sizeof c->save_pw, "%s", A.access);
    if (colon && A.remember_key && A.secret[0]) yb_snprintf(c->save_key, sizeof c->save_key, "%s", A.secret);
    c->save_card = A.save_card_now;
    A.remember_key = A.save_card_now = false;   /* (this time's choice: the next target starts without it) */
    vc.access_password = conn_access[slot][0] ? conn_access[slot] : NULL;
    vc.want = YR_PERM_VIEW | YR_PERM_CONTROL | YR_PERM_CLIP | YR_PERM_FILE | YR_PERM_AUDIO;
    vc.play_audio = true;
    vc.hooks.file = conn_file;
    vc.hooks.picture = conn_picture;
    vc.hooks.state = conn_state;
    vc.hooks.welcome = conn_welcome;
    vc.hooks.clip = clip_came;
    vc.hooks.cursor = conn_cursor;
    vc.hooks.displays = conn_displays;
    vc.hooks.u = c;
    c->vc = vc;   /* (its strings are this slot's statics: opened again with it) */
    c->want_display = -1;
    c->volume = 1;
    char err[256] = "";
    /* (the service installed: its one instance of this computer does the connecting, architecture.md; not reachable:
     * this window's own) */
    static char upipe[1100];
    if (A.by_service) {
        yr_conf_ui_pipe(upipe, sizeof upipe);
        vc.node.pipe = upipe;
        c->v = yr_viewer_open(&vc, err, sizeof err);
        vc.node.pipe = NULL;
    }
    if (!c->v) c->v = yr_viewer_open(&vc, err, sizeof err);
    c->view.v = c->v;
    if (!c->v) { c->state = YR_VS_CLOSED; yb_snprintf(c->why, sizeof c->why, "%s", err); }
    app_front_set(slot);
    A.page = PAGE_CONN;
    A.secret[0] = 0;   /* (a code is used once) */
    memset(A.access, 0, sizeof A.access);
}

void app_conn_close(int i) {
    conn_ui *c = &A.conns[i];
    if (!c->used) return;
    if (c->v) yr_viewer_close(c->v);
    yr_remote_view_free(&c->view, cui_app_ui(NULL));
    c->used = false;
    if (A.front == i) {
        A.front = -1;
        for (int k = 0; k < CONNS_MAX; k++) if (A.conns[k].used) { app_front_set(k); break; }
        if (A.front < 0 && A.page == PAGE_CONN) A.page = PAGE_HOME;
    }
}

/* (the service installed: its one instance does the connecting; else this window's) */
static yr_viewer *conn_open(yr_viewer_cfg *vc, char *err, size_t cap) {
    static char upipe[1100];
    yr_viewer *v = NULL;
    if (A.by_service) {
        yr_conf_ui_pipe(upipe, sizeof upipe);
        vc->node.pipe = upipe;
        v = yr_viewer_open(vc, err, cap);
        vc->node.pipe = NULL;
    }
    return v ? v : yr_viewer_open(vc, err, cap);
}

void app_conn_reopen(int i, bool relay) {
    conn_ui *c = &A.conns[i];
    if (!c->used) return;
    if (c->v) yr_viewer_close(c->v);
    c->v = NULL;
    c->view.v = NULL;
    yr_viewer_cfg vc = c->vc;
    vc.node.relays_only = relay || getenv("YREMOTE_RELAYS_ONLY");
    vc.password = NULL;   /* (a code is used once: the keys are pinned now) */
    c->relayed = relay;
    c->state = YR_VS_CONNECTING;
    c->why[0] = 0;
    char err[256] = "";
    c->v = conn_open(&vc, err, sizeof err);
    c->view.v = c->v;
    if (!c->v) { c->state = YR_VS_CLOSED; yb_snprintf(c->why, sizeof c->why, "%s", err); }
}

int app_conn_add_display(int i, int display) {
    conn_ui *o = &A.conns[i];
    int slot = -1;
    for (int k = 0; k < CONNS_MAX && slot < 0; k++) if (!A.conns[k].used) slot = k;
    if (!o->used || slot < 0) return -1;
    conn_ui *c = &A.conns[slot];
    memset(c, 0, sizeof *c);
    yr_remote_view_init(&c->view);
    c->view.keymap = &A.keymap;
    c->used = true;
    c->file_pct = -1;
    c->volume = 0;   /* (the first tab plays the sound: one is enough) */
    yb_snprintf(c->name, sizeof c->name, "%s", o->name);
    yb_snprintf(c->target, sizeof c->target, "%s", o->target);
    c->vc = o->vc;
    /* (its own libnpf folder, a copy of the first's: the same keys pinned; direct keys need nothing more) */
    yb_snprintf(conn_dir[slot], sizeof conn_dir[slot], "%s~%d", o->vc.node.data_dir ? o->vc.node.data_dir : A.dir, slot);
    if (o->vc.node.data_dir && !yr_exists(conn_dir[slot])) yr_copy_tree(o->vc.node.data_dir, conn_dir[slot], 0);
    c->vc.node.data_dir = conn_dir[slot];
    memcpy(conn_psk[slot], conn_psk[i], sizeof conn_psk[slot]);
    yb_snprintf(conn_host[slot], sizeof conn_host[slot], "%s", conn_host[i]);
    yb_snprintf(conn_access[slot], sizeof conn_access[slot], "%s", conn_access[i]);
    if (c->vc.psk) c->vc.psk = conn_psk[slot];
    if (c->vc.direct_host) c->vc.direct_host = conn_host[slot];
    if (c->vc.access_password) c->vc.access_password = conn_access[slot];
    c->vc.password = NULL;
    c->vc.hooks.u = c;
    c->want_display = display;
    char err[256] = "";
    c->v = conn_open(&c->vc, err, sizeof err);
    c->view.v = c->v;
    if (!c->v) { c->state = YR_VS_CLOSED; yb_snprintf(c->why, sizeof c->why, "%s", err); }
    app_front_set(slot);
    A.page = PAGE_CONN;
    return slot;
}

void app_conn_close_later(int i) {
    if (i >= 0 && i < CONNS_MAX && A.conns[i].used) A.conns[i].closing = true;
}

/* ---- what the window changes: this computer's password and key, the recent list, the prompt's answer ---- */

/* a small file in the data folder written aside, then renamed (never half written); private when secret */
static bool file_put(const char *name, const char *text, bool secret) {
    char p[1100], tmp[1110];
    yb_snprintf(p, sizeof p, "%s/%s", A.dir, name);
    yb_snprintf(tmp, sizeof tmp, "%s.tmp", p);
    FILE *f = yr_fopen(tmp, "wb");
    if (!f) return false;
    size_t n = strlen(text);
    bool ok = fwrite(text, 1, n, f) == n;
    ok = fclose(f) == 0 && ok;
    if (ok && secret) yr_chmod_private(tmp);
    if (ok) ok = yr_rename(tmp, p) == 0;
    if (!ok) yr_remove(tmp);
    return ok;
}

static void hosting_restart(void) {   /* (what it was started with changed: started again with the new) */
    if (A.hosting) { app_hosting_set(false); app_hosting_set(true); }
}

void app_password_set(const char *pw) {
    A.pw_short = strlen(pw) < YR_PW_MIN;
    if (A.pw_short) return;
    yr_conf pc;
    memset(&pc, 0, sizeof pc);
    if (yr_conf_set_password(A.dir, pw, strlen(pw), &pc)) {
        memcpy(A.pw_salt, pc.pw_salt, sizeof A.pw_salt);
        memcpy(A.pw_key, pc.pw_key, sizeof A.pw_key);
        A.has_pw = true;
        if (A.by_service) app_admin(ADMIN_PASSWORD);
    }
    hosting_restart();
}

void app_password_clear(void) {
    char p[1100];
    yb_snprintf(p, sizeof p, "%s/access", A.dir);
    yr_remove(p);
    A.has_pw = false;
    memset(A.pw_salt, 0, sizeof A.pw_salt);
    memset(A.pw_key, 0, sizeof A.pw_key);
    if (A.by_service) app_admin(ADMIN_PASSWORD);
    hosting_restart();
}

static void key_make(void) {
    static const char abc[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
    uint8_t r[12];
    yr_random(r, sizeof r);
    for (int i = 0; i < 12; i++) A.key[i] = abc[r[i] % (sizeof abc - 1)];
    A.key[12] = 0;
    file_put("direct-key", A.key, true);
}

void app_key_renew(void) {
    key_make();
    hosting_restart();   /* (the node's key comes from it: viewers with the old one cannot get in) */
}

/* this computer's number taken by another key (the platform gives a computer's number to its newest key): the host
 * stopped, its number's file put aside (node.json.old), started again: it enrols with its own key and gets the number
 * back. The window's host only (the service's is its own). false when there is nothing to do it to */
bool app_host_reenroll(void) {
    if (A.by_service || !A.plat_has_cred || !A.plat_id[0]) return false;
    bool was = A.hosting;
    app_hosting_set(false);
    static const char *const files[] = { "node.json", "node.json.bak" };
    for (int i = 0; i < 2; i++) {
        char from[1200], to[1210];
        yb_snprintf(from, sizeof from, "%s/host-%s/%s", A.dir, A.plat_id, files[i]);
        yb_snprintf(to, sizeof to, "%s.old", from);
        if (yr_exists(from)) { yr_remove(to); yr_rename(from, to); }
    }
    uv_mutex_lock(&A.prompt_lock);
    A.W.refused = YR_REFUSED_NONE;
    A.W.refused_why[0] = 0;
    A.W.number = 0;
    uv_mutex_unlock(&A.prompt_lock);
    (void)was;
    app_hosting_set(true);
    return true;
}

void app_cards_save(void) {
    if (A.demo) return;
    static char json[CARDS_FILE_MAX];
    size_t n = yr_cards_json(&A.cards, json, sizeof json);
    if (n) file_put("devices.json", json, false);
}

void app_local_clear(void) {
    memset(&A.recent, 0, sizeof A.recent);
    memset(&A.cards, 0, sizeof A.cards);
    if (A.demo) return;
    static const char *const files[] = { "recent.json", "devices.json" };
    for (int i = 0; i < 2; i++) {
        char pth[1100];
        yb_snprintf(pth, sizeof pth, "%s/%s", A.dir, files[i]);
        yr_remove(pth);
    }
}

int app_credentials_clear(void) {
    int n = app_secrets_clear();
    uv_mutex_lock(&A.prompt_lock);
    n += A.nsaved;
    memset(A.saved, 0, sizeof A.saved);
    A.nsaved = 0;
    if (!A.demo) lists_save();
    uv_mutex_unlock(&A.prompt_lock);
    return n;
}

void app_recent_save(void) {
    if (A.demo) return;
    static char json[YR_RECENT_FILE_MAX];
    size_t n = yr_recent_json(&A.recent, json, sizeof json);
    if (n) file_put("recent.json", json, false);
}

void app_ask_answer(unsigned perms) {
    uv_mutex_lock(&A.prompt_lock);
    if (perms && A.ask_trust && A.prompt_peer[0]) {   /* (the newest first; full: the oldest goes) */
        int at = -1;
        for (int i = 0; i < A.ntrusted && at < 0; i++) if (!strcmp(A.trusted[i].peer, A.prompt_peer)) at = i;
        if (at < 0) at = A.ntrusted < TRUST_MAX ? A.ntrusted++ : TRUST_MAX - 1;
        memmove(&A.trusted[1], &A.trusted[0], (size_t)at * sizeof A.trusted[0]);
        memset(&A.trusted[0], 0, sizeof A.trusted[0]);
        yb_snprintf(A.trusted[0].peer, sizeof A.trusted[0].peer, "%s", A.prompt_peer);
        yb_snprintf(A.trusted[0].name, sizeof A.trusted[0].name, "%s", A.prompt_who);
        A.trusted[0].perms = perms;
        A.trusted[0].at = (int64_t)time(NULL);
        lists_save();
    }
    A.prompt_answer = perms;
    A.prompt_done = true;
    uv_cond_broadcast(&A.prompt_cv);
    uv_mutex_unlock(&A.prompt_lock);
}

/* a small text file of the data folder, at most cap - 1 bytes (NUL ended); its length, -1 none */
static long file_get(const char *name, char *out, size_t cap) {
    char p[1100];
    yb_snprintf(p, sizeof p, "%s/%s", A.dir, name);
    FILE *f = yr_fopen(p, "rb");
    if (!f) return -1;
    size_t n = fread(out, 1, cap - 1, f);
    out[n] = 0;
    fclose(f);
    return (long)n;
}

/* ---- the worker: what waits (plans/08): the platform's config over HTTP, the temporary code, this computer's number
 * and account each second (the window's host node, or the service's over its pipe). Never the UI thread ---- */

#define WORK_EVERY_MS 1000
#define FETCH_TIMEOUT_S 20

#define SVC_NAME "yremote"

static struct { uv_thread_t t; uv_cond_t cv; bool stop, started; } WK;

/* a config at this address (a platform's address, or its link / JSON pasted): checked, for YRemote's model */
static char *platform_fetch(const char *addr, size_t *len, char *err, size_t errcap) {
    yr_platform p;
    const char *why = NULL;
    size_t al = strlen(addr);
    if (al && yr_platform_parse(addr, al, &p, &why)) {   /* (a link or the JSON itself) */
        bool ok = p.model_cred[0] && !strcmp(p.model, "yremote");
        yr_platform_free(&p);
        if (!ok) { yb_snprintf(err, errcap, "%s", S(STR_plat_not_yremote)); return NULL; }
        *len = al;
        return yb_strndup(addr, al);
    }
    char url[600];
    if (!yr_platform_address(addr, url, sizeof url - 20)) { yb_snprintf(err, errcap, "%s", S(STR_plat_bad_addr)); return NULL; }
    yb_snprintf(url + strlen(url), sizeof url - strlen(url), "?model=yremote");
    char *body = NULL, e2[200] = "";
    size_t n = 0;
    int st = yr_http(url, NULL, 0, FETCH_TIMEOUT_S, &body, &n, e2, sizeof e2);
    if (st != 200) {
        if (st < 0) yb_snprintf(err, errcap, "%s", e2);
        else yb_snprintf(err, errcap, st == 404 ? S(STR_plat_no_model) : "HTTP %d", st);
        free(body);
        return NULL;
    }
    bool parsed = yr_platform_parse(body, n, &p, &why);
    bool cred = parsed && p.model_cred[0];
    if (parsed) yr_platform_free(&p);
    if (!cred) {
        yb_snprintf(err, errcap, "%s", S(STR_plat_not_yremote));
        free(body);
        return NULL;
    }
    *len = n;
    return body;
}

static void random_code(char *out) {   /* CODE_LEN of a plain alphabet (no 0 O 1 l I: read out to the other side) */
    static const char abc[] = "23456789abcdefghjkmnpqrstuvwxyz";
    uint8_t r[CODE_LEN];
    yr_random(r, sizeof r);
    for (int i = 0; i < CODE_LEN; i++) out[i] = abc[r[i] % (sizeof abc - 1)];
    out[CODE_LEN] = 0;
}

/* ---- the account (plans/08 Y3, Y4): the window's own platform node, no number, logged in to list the account's
 * computers; a login also makes this computer's host (or the service's) the account's (its owner) ---- */

#define LIST_EVERY_US (30u * 1000000u)
#define LOGIN_WAIT_US (60u * 1000000u)   /* a login waits this long for the node to reach the platform, then fails */

static yr_node *ACCT;   /* (the worker's) */

static void json_str(char *out, size_t cap, const char *s) {   /* a JSON string's inside: quotes, backslashes, controls */
    size_t o = 0;
    for (; *s && o + 7 < cap; s++) {
        unsigned char ch = (unsigned char)*s;
        if (ch == '"' || ch == '\\') { out[o++] = '\\'; out[o++] = (char)ch; }
        else if (ch < 0x20) o += (size_t)yb_snprintf(out + o, cap - o, "\\u%04x", ch);
        else out[o++] = (char)ch;
    }
    out[o] = 0;
}

static void on_login(void *u, bool ok, const char *reply) {
    bool mine = u == NULL;   /* (NULL: the window's node; else this computer's, whose answer is only logged) */
    char err[200] = "";
    if (!ok) {
        if (!reply || !yr_reply_error(reply, strlen(reply), err, sizeof err)) yb_snprintf(err, sizeof err, "%s", S(STR_login_failed));
    }
    if (!mine) { if (!ok) fprintf(stderr, "yremote: this computer's login: %s\n", err); return; }
    uv_mutex_lock(&A.prompt_lock);
    A.W.logging_in = false;
    yb_snprintf(A.W.login_err, sizeof A.W.login_err, "%s", err);
    A.W.list_now = ok;
    uv_cond_signal(&WK.cv);
    uv_mutex_unlock(&A.prompt_lock);
    yb_wake_ui();
}

static void on_account(void *u, bool ok, const char *reply) {
    (void)u;
    char login[128] = "";
    if (ok && reply) yr_account_parse(reply, strlen(reply), login, sizeof login);
    uv_mutex_lock(&A.prompt_lock);
    yb_snprintf(A.W.acct_login, sizeof A.W.acct_login, "%s", login);
    uv_mutex_unlock(&A.prompt_lock);
    yb_wake_ui();
}

/* a page of device_list: gathered; the last (or the DEVICE_PAGES-th) puts them all in A.W.devices at once */
static void on_devices(void *u, bool ok, const char *reply) {
    static yr_device d[DEVICE_PAGE];   /* (libnpf's thread: one reply at a time) */
    int n = 0;
    bool complete = true;
    char next[YR_CURSOR_MAX];
    if (!ok || !reply || !yr_devices_parse_page(reply, strlen(reply), d, DEVICE_PAGE, &n, &complete, next)) return;
    uv_mutex_lock(&A.prompt_lock);
    if ((uint32_t)(uintptr_t)u != A.W.list_seq) { uv_mutex_unlock(&A.prompt_lock); return; }   /* (an older listing's) */
    for (int i = 0; i < n && A.W.npending < DEVICES_MAX; i++) A.W.pending[A.W.npending++] = d[i];
    if (!complete && next[0] && A.W.pages < DEVICE_PAGES && A.W.npending < DEVICES_MAX) {
        yb_snprintf(A.W.page_next, sizeof A.W.page_next, "%s", next);   /* (the worker asks for it) */
        uv_cond_signal(&WK.cv);
        uv_mutex_unlock(&A.prompt_lock);
        return;
    }
    memcpy(A.W.devices, A.W.pending, (size_t)A.W.npending * sizeof A.W.pending[0]);
    A.W.ndevices = A.W.npending;
    A.W.devices_more = !complete;
    A.W.devices_us = yr_now_us();
    A.W.page_next[0] = 0;
    uv_mutex_unlock(&A.prompt_lock);
    yb_wake_ui();
}

/* the node a login and the account's lists go on: the service's, else the window's host on the platform, else the
 * window's own account node (ACCT, opened while neither is there). Under A.host_lock */
static yr_node *plat_node(void) {
    if (A.svc) return A.svc;
    if (A.host && A.plat_has_cred) return yr_host_node(A.host);
    return ACCT;
}

/* the platform's web address from its config (wss://h:p/sig -> https://h:p) */
static bool web_base(const char *cfg, char *out, size_t cap) {
    yr_platform p;
    const char *why = NULL;
    if (!cfg || !yr_platform_parse(cfg, strlen(cfg), &p, &why)) return false;
    const char *u = p.server_url, *rest = strstr(u, "://");
    bool tls = !strncmp(u, "wss://", 6);
    bool ok = rest && (tls || !strncmp(u, "ws://", 5));
    if (ok) {
        rest += 3;
        size_t n = strcspn(rest, "/?#");
        yb_snprintf(out, cap, "%s://%.*s", tls ? "https" : "http", (int)n, rest);
    }
    yr_platform_free(&p);
    return ok;
}

#define LINK_WAIT_US (10u * 60u * 1000000u)   /* a browser login is polled this long at most (the platform keeps it 10 min) */

static void account_work(void) {
    static uint32_t gen;
    static uint64_t list_at, known_acct;
    static char cfg_now[YR_PLATFORM_MAX + 1];
    uv_mutex_lock(&A.prompt_lock);
    bool changed = gen != A.W.plat_gen;
    if (changed) yb_snprintf(cfg_now, sizeof cfg_now, "%s", A.W.plat_copy ? A.W.plat_copy : "");
    gen = A.W.plat_gen;
    bool login = A.W.login, logout = A.W.logout, list = A.W.list_now, link = A.W.link;
    char name[128], pw[128];
    yb_snprintf(name, sizeof name, "%s", A.W.login_name);
    yb_snprintf(pw, sizeof pw, "%s", A.W.login_pw);
    memset(A.W.login_pw, 0, sizeof A.W.login_pw);
    A.W.login = A.W.logout = A.W.list_now = A.W.link = false;
    uv_mutex_unlock(&A.prompt_lock);
    uv_mutex_lock(&A.host_lock);
    bool other = A.svc || (A.host && A.plat_has_cred);
    uv_mutex_unlock(&A.host_lock);
    /* the account node: only while there is a platform and no other node to log in on */
    if (changed || (other && ACCT)) { if (ACCT) { yr_node_close(ACCT); ACCT = NULL; } known_acct = 0; }
    if (!ACCT && !other && cfg_now[0]) {
        yr_platform p;
        const char *why = NULL;
        if (yr_platform_parse(cfg_now, strlen(cfg_now), &p, &why)) {
            char dir[1100], err[200] = "";
            yb_snprintf(dir, sizeof dir, "%s/account-%s", A.dir, p.id);
            yr_platform_free(&p);
            static const yr_node_hooks none;
            ACCT = yr_node_open(&(yr_node_cfg){ .data_dir = dir, .platform_json = cfg_now, .platform_len = strlen(cfg_now), .hooks = &none,
                                                .app_name = "yremote" }, err, sizeof err);
            if (!ACCT) fprintf(stderr, "yremote: the account's node: %s\n", err);
        }
    }
    /* a login (a password, or a claim code from the browser) waits for the node to reach the platform: LOGIN_WAIT_US */
    static char body[600];
    static uint64_t body_at;
    static bool due;
    if (login) {
        char n2[300], p2[300];
        json_str(n2, sizeof n2, name);
        json_str(p2, sizeof p2, pw);
        yb_snprintf(body, sizeof body, "{\"login\":\"%s\",\"password\":\"%s\"}", n2, p2);
        memset(p2, 0, sizeof p2);
        body_at = yr_now_us();
        due = true;
    }
    memset(pw, 0, sizeof pw);
    /* the browser login: a link, its page opened by the UI thread, polled until it gives a claim code */
    static yr_link L;
    static uint64_t link_at, poll_at;
    static char base[300];
    if (link && web_base(cfg_now, base, sizeof base)) {
        char url[400], host[128], b2[300], *out = NULL, err[160] = "";
        size_t n = 0;
        yr_host_name(host, sizeof host);
        json_str(b2, sizeof b2, host);
        char req[400];
        yb_snprintf(req, sizeof req, "{\"name\":\"YRemote\",\"host\":\"%s\"}", b2);
        yb_snprintf(url, sizeof url, "%s/api/link/start", base);
        int st = yr_http(url, req, strlen(req), 20, &out, &n, err, sizeof err);
        yr_link got;
        bool ok = st == 200 && out && yr_link_parse(out, n, &got) && got.device_code[0] && got.url[0];
        free(out);
        uv_mutex_lock(&A.prompt_lock);
        if (ok) {
            L = got;
            link_at = poll_at = yr_now_us();
            yb_snprintf(A.W.link_url, sizeof A.W.link_url, "%s", got.url);
            yb_snprintf(A.W.link_code, sizeof A.W.link_code, "%s", got.user_code);
            A.W.link_opened = false;
            A.W.linking = true;
            A.W.login_err[0] = 0;
        } else {
            A.W.linking = false;
            yb_snprintf(A.W.login_err, sizeof A.W.login_err, "%s", st < 0 ? err : S(STR_login_failed));
        }
        uv_mutex_unlock(&A.prompt_lock);
        yb_wake_ui();
    } else if (link) {
        uv_mutex_lock(&A.prompt_lock);
        yb_snprintf(A.W.login_err, sizeof A.W.login_err, "%s", S(STR_login_failed));
        uv_mutex_unlock(&A.prompt_lock);
    }
    if (L.device_code[0] && yr_now_us() - poll_at >= (uint64_t)L.interval * 1000000u) {
        poll_at = yr_now_us();
        char url[400], req[200], *out = NULL, err[160] = "";
        size_t n = 0;
        yb_snprintf(url, sizeof url, "%s/api/link/poll", base);
        yb_snprintf(req, sizeof req, "{\"device_code\":\"%s\"}", L.device_code);
        int st = yr_http(url, req, strlen(req), 20, &out, &n, err, sizeof err);
        yr_link r;
        bool got = st == 200 && out && yr_link_parse(out, n, &r);
        free(out);
        bool end = yr_now_us() - link_at > LINK_WAIT_US;
        if (got && !strcmp(r.status, "approved") && r.claim[0]) {   /* (the claim code: a login of its own) */
            char c2[160];
            json_str(c2, sizeof c2, r.claim);
            yb_snprintf(body, sizeof body, "{\"login\":\"#claim\",\"password\":\"%s\"}", c2);
            body_at = yr_now_us();
            due = true;
            end = true;
        } else if (got && (!strcmp(r.status, "denied") || !strcmp(r.status, "expired"))) end = true;
        if (end) {
            memset(&L, 0, sizeof L);
            uv_mutex_lock(&A.prompt_lock);
            A.W.linking = false;
            A.W.link_url[0] = A.W.link_code[0] = 0;
            if (!due) yb_snprintf(A.W.login_err, sizeof A.W.login_err, "%s", S(STR_login_failed));
            else A.W.logging_in = true;
            uv_mutex_unlock(&A.prompt_lock);
            yb_wake_ui();
        }
    }
    uv_mutex_lock(&A.host_lock);
    yr_node *nd = plat_node();
    if (due && nd) {
        bool on = false;
        yr_node_number(nd, &on);
        if (on) {
            due = false;
            if (yr_node_request(nd, "account_login", body, true, on_login, NULL) != 0) on_login(NULL, false, NULL);
        }
    }
    if (due && yr_now_us() - body_at > LOGIN_WAIT_US) { due = false; on_login(NULL, false, NULL); }
    if (!due) memset(body, 0, sizeof body);
    if (logout && nd) yr_node_request(nd, "account_logout", "{}", false, NULL, NULL);
    uint64_t acct = nd ? yr_node_account(nd) : 0;
    if (acct && acct != known_acct) { known_acct = acct; yr_node_request(nd, "account_get", "{}", false, on_account, NULL); list = true; }
    if (!acct) known_acct = 0;
    uint64_t now = yr_now_us();
    uv_mutex_lock(&A.prompt_lock);
    char page[YR_CURSOR_MAX];
    yb_snprintf(page, sizeof page, "%s", A.W.page_next);
    A.W.page_next[0] = 0;
    uint32_t seq = A.W.list_seq;
    bool start = acct && (list || now - list_at > LIST_EVERY_US);
    if (start) { seq = ++A.W.list_seq; A.W.npending = 0; A.W.pages = 1; page[0] = 0; }
    else if (page[0]) A.W.pages++;
    uv_mutex_unlock(&A.prompt_lock);
    if (start || (acct && page[0])) {   /* (a new listing from its first page, or the next page of this one) */
        if (start) list_at = now;
        char body[160];
        if (page[0]) yb_snprintf(body, sizeof body, "{\"model\":\"yremote\",\"limit\":%d,\"cursor\":\"%s\"}", DEVICE_PAGE, page);
        else yb_snprintf(body, sizeof body, "{\"model\":\"yremote\",\"limit\":%d}", DEVICE_PAGE);
        yr_node_request(nd, "device_list", body, false, on_devices, (void *)(uintptr_t)seq);
    }
    uv_mutex_unlock(&A.host_lock);
    uv_mutex_lock(&A.prompt_lock);
    bool newacct = A.W.acct != acct;
    A.W.acct = acct;
    if (!acct) A.W.acct_login[0] = 0;
    if (newacct) {   /* (another account, or none: the old one's computers not shown a moment longer) */
        A.W.ndevices = 0;
        A.W.devices_us = 0;
        if (!acct) { A.W.list_seq++; A.W.page_next[0] = 0; }   /* (a new account's listing began above with a seq of its own) */
    }
    uv_mutex_unlock(&A.prompt_lock);
    if (newacct) yb_wake_ui();
}

void app_link_login(void) {
    uv_mutex_lock(&A.prompt_lock);
    A.W.link = true;
    A.W.linking = true;
    A.W.login_err[0] = 0;
    uv_cond_signal(&WK.cv);
    uv_mutex_unlock(&A.prompt_lock);
}

void app_login(const char *login, const char *password) {
    uv_mutex_lock(&A.prompt_lock);
    yb_snprintf(A.W.login_name, sizeof A.W.login_name, "%s", login);
    yb_snprintf(A.W.login_pw, sizeof A.W.login_pw, "%s", password);
    A.W.login = true;
    A.W.logging_in = true;
    A.W.login_err[0] = 0;
    uv_cond_signal(&WK.cv);
    uv_mutex_unlock(&A.prompt_lock);
}

void app_logout(void) {
    uv_mutex_lock(&A.prompt_lock);
    A.W.logout = true;
    uv_cond_signal(&WK.cv);
    uv_mutex_unlock(&A.prompt_lock);
}

/* the background service's buttons: this program again as an administrator (the system asks the person), one job at a
 * time; then the service looked at, and its pipe opened or closed to follow it (the worker's: A.svc under host_lock) */
static void work_poke(void);

static void admin_work(void) {
    uv_mutex_lock(&A.prompt_lock);
    unsigned want = A.W.admin_want;
    int job = want & ADMIN_INSTALL ? ADMIN_INSTALL : want & ADMIN_UNINSTALL ? ADMIN_UNINSTALL
            : want & ADMIN_PASSWORD ? ADMIN_PASSWORD : want & ADMIN_PLATFORM ? ADMIN_PLATFORM : 0;
    A.W.admin_want &= ~(unsigned)job;
    A.W.admin_running = job;
    uv_mutex_unlock(&A.prompt_lock);
    if (job) {
        yb_wake_ui();
        char self[1024], err[200] = "";
        int code = -1;
        const char *args[3];
        int n = 0;
        if (job == ADMIN_INSTALL) { args[n++] = "--install-service"; args[n++] = "--user-dir"; args[n++] = A.dir; }
        if (job == ADMIN_UNINSTALL) args[n++] = "--uninstall-service";
        if (job == ADMIN_PASSWORD) { args[n++] = "--take-password"; args[n++] = A.dir; }
        if (job == ADMIN_PLATFORM) { args[n++] = "--take-platform"; args[n++] = A.dir; }
        if (yr_self_path(self, sizeof self)) code = yr_run_admin(self, args, n, err, sizeof err);
        else yb_snprintf(err, sizeof err, "this program's path");
        uv_mutex_lock(&A.prompt_lock);
        A.W.admin_running = 0;
        A.W.admin_last = job;
        A.W.admin_end = code == 0 ? 0 : code < 0 && !strcmp(err, "canceled") ? 1 : 2;
        if (code > 0 && !err[0]) yb_snprintf(err, sizeof err, "#%d", code);
        yb_snprintf(A.W.admin_err, sizeof A.W.admin_err, "%s", code == 0 ? "" : err);
        uv_mutex_unlock(&A.prompt_lock);
    }
    bool inst = yr_svc_installed(SVC_NAME);
    uv_mutex_lock(&A.host_lock);
    if (inst && !A.svc) {   /* (just installed, or it was not up yet at the start: tried again each round) */
        static const yr_node_hooks none;
        static char upipe[1100];
        yr_conf_ui_pipe(upipe, sizeof upipe);
        char e2[200] = "";
        A.svc = yr_node_open(&(yr_node_cfg){ .pipe = upipe, .hooks = &none }, e2, sizeof e2);
    } else if (!inst && A.svc) {
        yr_node_close(A.svc);
        A.svc = NULL;
    }
    uv_mutex_unlock(&A.host_lock);
    uv_mutex_lock(&A.prompt_lock);
    bool changed = A.W.svc_installed != inst || job;
    A.W.svc_installed = inst;
    uv_mutex_unlock(&A.prompt_lock);
    if (changed) yb_wake_ui();
}

void app_admin(unsigned what) {
    uv_mutex_lock(&A.prompt_lock);
    A.W.admin_want |= what;
    A.W.admin_end = -1;
    A.W.admin_err[0] = 0;
    work_poke();
    uv_mutex_unlock(&A.prompt_lock);
}

void app_service_follow(void) {
    uv_mutex_lock(&A.prompt_lock);
    bool inst = A.W.svc_installed;
    uv_mutex_unlock(&A.prompt_lock);
    if (inst == A.by_service) return;
    A.by_service = inst;
    if (inst && A.hosting) app_hosting_set(false);   /* (the service hosts now: the window's own host would be a second) */
}

static void work_run(void *arg) {
    (void)arg;
    uv_mutex_lock(&A.prompt_lock);
    while (!WK.stop) {
        uv_mutex_unlock(&A.prompt_lock);
        account_work();
        uv_mutex_lock(&A.prompt_lock);
        bool fetch = A.W.fetch, renew = A.W.renew;
        char addr[256];
        yb_snprintf(addr, sizeof addr, "%s", A.W.fetch_addr);
        A.W.fetch = A.W.renew = false;
        if (fetch) A.W.fetching = true;
        uv_mutex_unlock(&A.prompt_lock);
        if (fetch) {
            char err[200] = "";
            size_t n = 0;
            char *cfg = platform_fetch(addr, &n, err, sizeof err);
            uv_mutex_lock(&A.prompt_lock);
            free(A.W.fetched);
            A.W.fetched = cfg;
            A.W.fetched_len = n;
            yb_snprintf(A.W.fetch_err, sizeof A.W.fetch_err, "%s", cfg ? "" : err);
            A.W.fetching = false;
            uv_mutex_unlock(&A.prompt_lock);
            yb_wake_ui();
        }
        admin_work();
        /* this computer on the platform: the service's instance, or the window's host */
        uint64_t num = 0, acct = 0;
        bool online = false;
        char code[160] = "", refused_why[96] = "";
        int refused = YR_REFUSED_NONE;
        uv_mutex_lock(&A.host_lock);
        yr_node *nd = A.svc ? A.svc : A.host && A.plat_has_cred ? yr_host_node(A.host) : NULL;
        static bool renew_later;   /* (the worker's: asked before the host's node was there, done once it is) */
        renew = renew || renew_later;
        renew_later = renew && !nd;
        if (nd) {
            if (renew) {
                char fresh[CODE_LEN + 1];
                random_code(fresh);
                if (getenv("YREMOTE_CODE") && strlen(getenv("YREMOTE_CODE")) == CODE_LEN) memcpy(fresh, getenv("YREMOTE_CODE"), CODE_LEN);   /* (tests) */
                yr_node_pairing_set(nd, fresh);
            }
            num = yr_node_number(nd, &online);
            acct = yr_node_account(nd);
            if (num) yr_node_pairing_get(nd, code, sizeof code);
            if (!online) refused = yr_node_refused(nd, refused_why, sizeof refused_why);   /* (libnpf's status: only while not online) */
        }
        uv_mutex_unlock(&A.host_lock);
        uv_mutex_lock(&A.prompt_lock);
        bool changed = A.W.number != num || A.W.online != online || A.W.account != acct || strcmp(A.W.code, code) || A.W.refused != refused;
        A.W.refused = refused;
        yb_snprintf(A.W.refused_why, sizeof A.W.refused_why, "%s", refused_why);
        A.W.number = num;
        A.W.online = online;
        A.W.account = acct;
        yb_snprintf(A.W.code, sizeof A.W.code, "%s", code);
        if (changed) yb_wake_ui();
        if (!WK.stop && !A.W.fetch && !A.W.renew && !A.W.login && !A.W.logout && !A.W.list_now && !A.W.page_next[0] && !A.W.link && !A.W.admin_want) uv_cond_timedwait(&WK.cv, &A.prompt_lock, (uint64_t)WORK_EVERY_MS * 1000000u);
    }
    uv_mutex_unlock(&A.prompt_lock);
    if (ACCT) { yr_node_close(ACCT); ACCT = NULL; }
}

static void work_poke(void) { uv_cond_signal(&WK.cv); }   /* (under A.prompt_lock) */

void app_platform_fetch(const char *addr) {
    uv_mutex_lock(&A.prompt_lock);
    yb_snprintf(A.W.fetch_addr, sizeof A.W.fetch_addr, "%s", addr);
    A.W.fetch = true;
    A.W.fetch_err[0] = 0;
    work_poke();
    uv_mutex_unlock(&A.prompt_lock);
}

void app_platform_take(void) {
    uv_mutex_lock(&A.prompt_lock);
    char *cfg = A.W.fetched;
    size_t n = A.W.fetched_len;
    A.W.fetched = NULL;
    uv_mutex_unlock(&A.prompt_lock);
    if (!cfg) return;
    if (!file_put("platform.json", cfg, false)) { free(cfg); return; }
    free(A.platform);
    A.platform = cfg;
    A.platform_len = n;
    plat_meta();
    if (A.by_service) app_admin(ADMIN_PLATFORM);
    hosting_restart();
}

void app_platform_clear(void) {
    char p[1100];
    yb_snprintf(p, sizeof p, "%s/platform.json", A.dir);
    yr_remove(p);
    free(A.platform);
    A.platform = NULL;
    A.platform_len = 0;
    plat_meta();
    if (A.by_service) app_admin(ADMIN_PLATFORM);
    hosting_restart();
}

void app_code_renew(void) {
    uv_mutex_lock(&A.prompt_lock);
    A.W.renew = true;
    work_poke();
    uv_mutex_unlock(&A.prompt_lock);
}

void app_trust_forget(int i) {
    uv_mutex_lock(&A.prompt_lock);
    if (i >= 0 && i < A.ntrusted) {
        memmove(&A.trusted[i], &A.trusted[i + 1], (size_t)(A.ntrusted - i - 1) * sizeof A.trusted[0]);
        A.ntrusted--;
        lists_save();
    }
    uv_mutex_unlock(&A.prompt_lock);
}

const char *app_saved_pw(const char *target) {
    for (int i = 0; i < A.nsaved; i++) if (!strcmp(A.saved[i].target, target)) return A.saved[i].pw;
    return NULL;
}

/* (the UI thread) a connection went live with "remember": its password kept for its target */
void app_saved_note(conn_ui *c) {
    if (!c->save_pw[0]) return;
    int at = -1;
    for (int i = 0; i < A.nsaved && at < 0; i++) if (!strcmp(A.saved[i].target, c->target)) at = i;
    if (at < 0) at = A.nsaved < SAVED_MAX ? A.nsaved++ : SAVED_MAX - 1;
    memmove(&A.saved[1], &A.saved[0], (size_t)at * sizeof A.saved[0]);
    yb_snprintf(A.saved[0].target, sizeof A.saved[0].target, "%s", c->target);
    yb_snprintf(A.saved[0].pw, sizeof A.saved[0].pw, "%s", c->save_pw);
    A.saved[0].at = (int64_t)time(NULL);
    memset(c->save_pw, 0, sizeof c->save_pw);
    uv_mutex_lock(&A.prompt_lock);
    lists_save();
    uv_mutex_unlock(&A.prompt_lock);
}

/* ---- the service's commands (host.md): --service, --agent, --install-service, --uninstall-service ---- */

static void on_signal(int sig) { (void)sig; yr_service_stop_signal(); }

static void stderr_to(const char *dir, const char *name);

static int svc_run(void) {
    char dir[1100];
    yr_conf_service_dir(dir, sizeof dir);
    yr_service_opts o;
    memset(&o, 0, sizeof o);
    o.dir = dir;
#ifdef _WIN32
    o.spawn_agent = true;       /* (macOS: launchd starts the session processes, a LaunchAgent in each Aqua session) */
    o.console_session = true;
#endif
    o.system_only = true;
    o.verbose = true;
    stderr_to(dir, "service");
    return yr_service_run(&o);
}

/* a process with no console (run by the service manager, launchd, the service): stderr into <dir>/<name>.log, started
 * afresh when it grew past 1 MB */
static void stderr_to(const char *dir, const char *name) {
    char p[1200];
    yb_snprintf(p, sizeof p, "%s/%s.log", dir, name);
    FILE *f = yr_fopen(p, "rb");
    long size = 0;
    if (f) { fseek(f, 0, SEEK_END); size = ftell(f); fclose(f); }
    yr_mkdir(dir);
    /* (a session process run as the person cannot write the service's folder: its own then; neither, stderr stays.
     * Tried first: a freopen that fails leaves stderr closed, and the next write to it ends the process) */
    FILE *t = yr_fopen(p, "a");
    if (!t) {
        const char *home = getenv("LOCALAPPDATA") ? getenv("LOCALAPPDATA") : getenv("HOME");
        if (!home) return;
        char d2[1100];
        yb_snprintf(d2, sizeof d2, "%s/yremote", home);
        yr_mkdir(d2);
        yb_snprintf(p, sizeof p, "%s/%s.log", d2, name);
        t = yr_fopen(p, "a");
        if (!t) return;
        f = yr_fopen(p, "rb");
        size = 0;
        if (f) { fseek(f, 0, SEEK_END); size = ftell(f); fclose(f); }
    }
    fclose(t);
    if (!freopen(p, size > (1 << 20) ? "w" : "a", stderr)) return;
    setvbuf(stderr, NULL, _IONBF, 0);
}

#define TAKE_FILE_MAX 65536        /* a file --take-* copies: longer refused (platform.json is a few KB) */

/* <from>/<name> copied over <to>/<name> (written aside, then renamed); not in from: removed from to. false on failure */
static bool copy_one(const char *from, const char *to, const char *name) {
    char src[1200], dst[1200], tmp[1210];
    yb_snprintf(src, sizeof src, "%s/%s", from, name);
    yb_snprintf(dst, sizeof dst, "%s/%s", to, name);
    yb_snprintf(tmp, sizeof tmp, "%s.tmp", dst);
    FILE *f = yr_fopen(src, "rb");
    if (!f) { yr_remove(dst); return !yr_exists(dst); }
    static char buf[TAKE_FILE_MAX + 1];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n > TAKE_FILE_MAX) return false;
    FILE *o = yr_fopen(tmp, "wb");
    bool ok = o && fwrite(buf, 1, n, o) == n;
    if (o) ok = fclose(o) == 0 && ok;
    memset(buf, 0, n);
    if (ok) yr_chmod_private(tmp);
    if (!ok || yr_rename(tmp, dst) != 0) { yr_remove(tmp); return false; }
    return true;
}

static bool stderr_is_terminal(void) {
#ifdef _WIN32
    return _isatty(_fileno(stderr)) != 0;
#else
    return isatty(STDERR_FILENO) != 0;
#endif
}

static const char *arg_after(int argc, char **argv, const char *name) {
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], name)) return argv[i + 1];
    return NULL;
}

/* the command's exit code, or -1 when argv holds none (the window) */
static int service_command(int argc, char **argv) {
    if (argc < 2) return -1;
    const char *cmd = argv[1];
    char dir[1100], err[256] = "";
    yr_conf_service_dir(dir, sizeof dir);
    if (!strcmp(cmd, "--service")) {
        signal(SIGINT, on_signal);
        signal(SIGTERM, on_signal);
        if (yr_svc_dispatch(SVC_NAME, svc_run, yr_service_stop)) return 0;   /* (Windows: run by the service manager) */
        return svc_run();
    }
    if (!strcmp(cmd, "--agent")) {
        const char *d = arg_after(argc, argv, "--dir");
        const char *p = arg_after(argc, argv, "--pipe");
        char pipe[1100];
        if (!p) { yr_conf_agent_pipe(d ? d : dir, pipe, sizeof pipe); p = pipe; }
        signal(SIGINT, on_signal);
        signal(SIGTERM, on_signal);
        stderr_to(d ? d : dir, "agent");
        int mode = 0;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--as-user")) mode = 1;
            if (!strcmp(argv[i], "--steps-aside")) mode = 2;
        }
        return yr_agent_run_as(d ? d : dir, p, NULL, mode);
    }
    if (!strcmp(cmd, "--install-service")) {
        /* this user's identity, key, password and platform go to the service's folder (the number stays the same).
         * --user-dir: whose (the window's button: run as an administrator, maybe another account, HOME not the person's) */
        char user[1100], self[1024];
        const char *home = getenv("HOME") ? getenv("HOME") : getenv("USERPROFILE");
        yb_snprintf(user, sizeof user, "%s/.yremote", home ? home : ".");
        if (arg_after(argc, argv, "--user-dir")) yb_snprintf(user, sizeof user, "%s", arg_after(argc, argv, "--user-dir"));
        /* a folder already there with no service: anyone may have made it (ProgramData lets users): set aside, never
         * read (a planted access password or key would let them in); unless it is an earlier install's, locked to SYSTEM
         * and the administrators and owned by them (the uninstaller keeps it: the same number and password again) */
        if (yr_exists(dir) && !yr_svc_installed(SVC_NAME) && !yr_dir_is_system_locked(dir)) {
            char aside[1200];
            uint8_t r[4];
            yr_random(r, sizeof r);
            yb_snprintf(aside, sizeof aside, "%s.old-%02x%02x%02x%02x", dir, r[0], r[1], r[2], r[3]);
            if (yr_rename(dir, aside) != 0) { fprintf(stderr, "yremote: %s is there and cannot be set aside\n", dir); return 1; }
            fprintf(stderr, "yremote: the folder that was there is now %s\n", aside);
        }
        if (yr_dir_lock_system(dir) != 0) { fprintf(stderr, "yremote: cannot make %s for the system only\n", dir); return 1; }
        /* (what the service's folder has already is never overwritten: its identity, key and password stay; an upgrade
         * or an installer's run again must not put this user's over them) */
        if (yr_exists(user) && yr_copy_tree(user, dir, 0) != 0) fprintf(stderr, "yremote: some of %s was not copied to %s\n", user, dir);
        if (!yr_self_path(self, sizeof self) || !yr_svc_install(SVC_NAME, "YRemote", self, err, sizeof err)) {
            fprintf(stderr, "yremote: cannot install the service: %s\n", err);
            return 1;
        }
        /* (decisions A5: without the allow rule, a "public" network's blocking rule keeps everyone out) */
        if (!yr_firewall_allow("YRemote", self, err, sizeof err)) fprintf(stderr, "yremote: the firewall rule: %s\n", err);
        printf("yremote: the service is installed (%s)\n", dir);
        return 0;
    }
    if (!strcmp(cmd, "--status") || !strcmp(cmd, "--new-code")) {   /* (the service's number and code: a computer with no window) */
        static const yr_node_hooks none;
        char upipe[1100], e2[200] = "";
        yr_conf_ui_pipe(upipe, sizeof upipe);
        yr_node *n = yr_node_open(&(yr_node_cfg){ .pipe = upipe, .hooks = &none }, e2, sizeof e2);
        if (!n) { fprintf(stderr, "yremote: the service is not reachable: %s\n", e2); return 1; }
        if (!strcmp(cmd, "--new-code")) {
            char fresh[CODE_LEN + 1];
            random_code(fresh);
            if (yr_node_pairing_set(n, fresh) != 0) fprintf(stderr, "yremote: the code was not changed\n");
        }
        bool online = false;
        uint64_t num = yr_node_number(n, &online);
        char code[160] = "";
        if (num) yr_node_pairing_get(n, code, sizeof code);
        printf("number %llu%s\ncode %s\naccount %llu\n", (unsigned long long)num, online ? "" : " (not online)", code[0] ? code : "-",
               (unsigned long long)yr_node_account(n));
        yr_node_close(n);
        return 0;
    }
    if (!strcmp(cmd, "--set-password") && argc > 2) {   /* (the access password: the service's, an administrator; else this user's) */
        const char *pw = argv[2];
        if (strlen(pw) < YR_PW_MIN) { fprintf(stderr, "yremote: at least %d characters\n", YR_PW_MIN); return 1; }
        bool svc = yr_svc_installed(SVC_NAME);
        char udir[1100];
        const char *home = getenv("HOME") ? getenv("HOME") : getenv("USERPROFILE");
        yb_snprintf(udir, sizeof udir, "%s/.yremote", home ? home : ".");
        const char *to = svc ? dir : udir;
        if (!svc) yr_mkdir(udir);
        yr_conf pc;
        memset(&pc, 0, sizeof pc);
        if (!yr_conf_set_password(to, pw, strlen(pw), &pc)) { fprintf(stderr, "yremote: cannot write %s (an administrator?)\n", to); return 1; }
        if (svc && !yr_svc_restart(SVC_NAME, err, sizeof err)) fprintf(stderr, "yremote: restart the service: %s\n", err);
        printf("yremote: the access password is set (%s)\n", to);
        return 0;
    }
    if (!strcmp(cmd, "--set-platform") && argc > 2) {   /* (plans/08: the service's computer on a platform) */
        strings_init();
        char perr[200] = "";
        size_t pn = 0;
        char *cfg = platform_fetch(argv[2], &pn, perr, sizeof perr);
        if (!cfg) { fprintf(stderr, "yremote: %s\n", perr); return 1; }
        char p[1200], tmp[1210];
        yb_snprintf(p, sizeof p, "%s/platform.json", dir);
        yb_snprintf(tmp, sizeof tmp, "%s.tmp", p);
        FILE *f = yr_fopen(tmp, "wb");
        bool ok = f && fwrite(cfg, 1, pn, f) == pn;
        if (f) ok = fclose(f) == 0 && ok;
        free(cfg);
        if (!ok || yr_rename(tmp, p) != 0) { fprintf(stderr, "yremote: cannot write %s (an administrator?)\n", p); return 1; }
        if (yr_svc_installed(SVC_NAME) && !yr_svc_restart(SVC_NAME, err, sizeof err)) fprintf(stderr, "yremote: restart the service: %s\n", err);
        printf("yremote: the service's platform is set (%s)\n", p);
        return 0;
    }
    if ((!strcmp(cmd, "--take-password") || !strcmp(cmd, "--take-platform")) && argc > 2) {
        /* (the window's buttons, as an administrator: the person's access password (its salt and key, never the password)
         * or platform set in their own folder argv[2], made the service's too; none there: the service's removed) */
        if (!yr_svc_installed(SVC_NAME)) { fprintf(stderr, "yremote: no service\n"); return 1; }
        const char *name = !strcmp(cmd, "--take-password") ? "access" : "platform.json";
        if (!copy_one(argv[2], dir, name)) { fprintf(stderr, "yremote: cannot write %s/%s (an administrator?)\n", dir, name); return 1; }
        if (!yr_svc_restart(SVC_NAME, err, sizeof err)) fprintf(stderr, "yremote: restart the service: %s\n", err);
        printf("yremote: the service's %s is the same as %s's\n", name, argv[2]);
        return 0;
    }
    if (!strcmp(cmd, "--uninstall-service")) {
        if (!yr_svc_uninstall(SVC_NAME, err, sizeof err)) { fprintf(stderr, "yremote: %s\n", err); return 1; }
        char self[1024];
        if (yr_self_path(self, sizeof self)) yr_firewall_remove("YRemote", self);
        printf("yremote: the service is removed (its folder %s is kept)\n", dir);
        return 0;
    }
    return -1;
}

#ifdef _WIN32
/* a windowed program: a command typed in a console (--status, --install-service) prints into that console; one run with
 * its output already given somewhere (the installer's nsExec, a pipe) keeps it there. The window and the service: none */
static void console_for_commands(int argc, char **argv) {
    if (argc < 2 || !strcmp(argv[1], "--service") || !strcmp(argv[1], "--agent")) return;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out && out != INVALID_HANDLE_VALUE) return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    if (!freopen("CONOUT$", "w", stdout)) return;
    if (!freopen("CONOUT$", "w", stderr)) return;
    printf("\n");   /* (the prompt came back before this ran: the output starts on a line of its own) */
}
#endif

/* decoded -> handed to the display, for the picture drawn in the last frame (plans/09 S1): its present comes with this
 * cui_app_frame. Kept for the details card's line; YREMOTE_PRESENT_LOG: p50 / p95 on stderr every 2 s */
#define PRESENT_N 256
static float present_ms[PRESENT_N], take_ms[PRESENT_N], render_ms[PRESENT_N];
static uint64_t frame_built_us;
static int npresent;
static double present_logged;
double app_present_p50, app_present_p95;
static int cmp_present(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}
static void present_measure(cui_app *app) {
    if (A.front < 0 || !A.conns[A.front].used) return;
    yr_remote_view *rv = &A.conns[A.front].view;
    if (!rv->drawn_dec_us) return;
    double at = cui_app_last_present(app) * 1e6;
    if (at > (double)rv->drawn_dec_us) {
        take_ms[npresent % PRESENT_N] = (float)((double)(rv->drawn_take_us - rv->drawn_dec_us) / 1000.0);
        render_ms[npresent % PRESENT_N] = frame_built_us && at > (double)frame_built_us ? (float)((at - (double)frame_built_us) / 1000.0) : 0;
        present_ms[npresent++ % PRESENT_N] = (float)((at - (double)rv->drawn_dec_us) / 1000.0);
    }
    rv->drawn_dec_us = 0;
    double now = cui_app_last_present(app);
    if (now - present_logged < 2 || npresent < 8) return;
    present_logged = now;
    int n = npresent < PRESENT_N ? npresent : PRESENT_N;
    float t[PRESENT_N];
    memcpy(t, present_ms, sizeof(float) * (size_t)n);
    qsort(t, (size_t)n, sizeof t[0], cmp_present);
    app_present_p50 = t[n / 2];
    app_present_p95 = t[(int)(n * 0.95)];
    memcpy(t, take_ms, sizeof(float) * (size_t)n);
    qsort(t, (size_t)n, sizeof t[0], cmp_present);
    float r[PRESENT_N];
    memcpy(r, render_ms, sizeof(float) * (size_t)n);
    qsort(r, (size_t)n, sizeof r[0], cmp_present);
    if (getenv("YREMOTE_PRESENT_LOG"))
        fprintf(stderr, "yremote: decoded -> presented p50 %.1f p95 %.1f ms; decoded -> taken p50 %.1f p95 %.1f; built -> "
                "presented p50 %.1f p95 %.1f (the last %d)\n",
                app_present_p50, app_present_p95, t[n / 2], t[(int)(n * 0.95)], r[n / 2], r[(int)(n * 0.95)], n);
}

int main(int argc, char **argv) {
    yr_ident_set(&yremote_ident);   /* (libyremote: before anything of it runs) */
#ifdef _WIN32
    console_for_commands(argc, argv);
#endif
    int sc = service_command(argc, argv);
    if (sc >= 0) return sc;
    strings_init();
    uv_mutex_init(&A.prompt_lock);   /* (before data_dir: plat_meta takes it) */
    data_dir();
    /* started from the Finder, the Start menu or a shortcut: what it says (the host's and the connections' errors) into
     * <data>/yremote.log (1 MB, then afresh), so a failure has its reason somewhere */
    if (!stderr_is_terminal()) stderr_to(A.dir, "yremote");
    uv_mutex_init(&A.host_lock);
    uv_cond_init(&WK.cv);
    uv_mutex_init(&CLIP.lock);
    CLIP.seen = CLIP.ours = yr_clip_count();   /* (what was copied before the start is not sent) */
    uv_cond_init(&A.prompt_cv);
    A.front = -1;
    A.sidebar = true;
    A.clip_on = true;
    if (getenv("YREMOTE_DEMO")) app_demo_init();   /* (a look at the design: made-up devices and sessions) */
    app_secrets_init(A.dir, A.demo);               /* (a demo's in memory: nothing reaches the Keychain) */
    yr_host_name(A.name, sizeof A.name);
    int win_w = 1280, win_h = 800;   /* (YREMOTE_WINDOW=WxH: a small window to check the layout in) */
    if (getenv("YREMOTE_WINDOW")) sscanf(getenv("YREMOTE_WINDOW"), "%dx%d", &win_w, &win_h);
    cui_app *app = cui_app_create(&(cui_app_desc){ .title = S(STR_app), .width = win_w, .height = win_h, .min_width = 760,
                                                   .min_height = 520, .renderer = CUI_RENDERER_GPU,
                                                   /* (YREMOTE_LIGHT, YREMOTE_DARK: that theme, not the system's: screenshots) */
                                                   .follow_system_theme = !getenv("YREMOTE_LIGHT") && !getenv("YREMOTE_DARK"),
                                                   .accent = CUI_ACCENT_NEUTRAL,
#ifdef __APPLE__
                                                   /* (the window's buttons over the sidebar's card, as ycode's: window.c) */
                                                   .custom_titlebar = true, .titlebar_height = 2 * KIT_MARGIN + KIT_TOP_BAR,
                                                   .titlebar_buttons_left = KIT_TRAFFIC_LEFT,
#endif
                                                   .theme = getenv("YREMOTE_DARK") ? CUI_THEME_DARK : CUI_THEME_LIGHT });
    if (!app) return 1;
    A.app = app;
    kit_look_install(cui_app_ui(app));   /* (ykit's palette: its Day and Night themes, following the system) */
    yr_wake_window(cui_app_native_window(app));   /* (Windows: where the wake message goes) */
    {   /* the characters CUI's fonts lack (Chinese): the system's font behind every role */
        cui_ctx *ui = cui_app_ui(app);
        yr_font_file reg, med;
        if (yr_font_cjk(false, &reg)) {
            cui_font r = cui_font_load_memory_face(ui, reg.data, reg.size, false, reg.face);
            cui_font m = yr_font_cjk(true, &med) ? cui_font_load_memory_face(ui, med.data, med.size, false, med.face) : r;
            if (m < 0) m = r;
            if (r >= 0) {
                cui_font_add_fallback(ui, CUI_FONT_BODY, r);
                cui_font_add_fallback(ui, CUI_FONT_MONO, r);
                cui_font_add_fallback(ui, CUI_FONT_MEDIUM, m);
                cui_font_add_fallback(ui, CUI_FONT_DISPLAY, m);
            }
        }
    }
    cui_app_set_key_hook(app, on_key, NULL);
    A.by_service = A.W.svc_installed = yr_svc_installed(SVC_NAME);   /* (the worker opens its pipe: admin_work) */
    WK.started = uv_thread_create(&WK.t, work_run, NULL) == 0;
    if (getenv("YREMOTE_PLATFORM") && !A.platform) app_platform_fetch(getenv("YREMOTE_PLATFORM"));   /* (tests: "Use" on the page) */
    if (getenv("YREMOTE_LINK_LOGIN")) app_link_login();   /* (tests: the page's "Log in with the browser") */
    if (getenv("YREMOTE_LOGIN") && strchr(getenv("YREMOTE_LOGIN"), ':')) {   /* (tests: "name:password", as the page's login) */
        char lg[300];
        yb_snprintf(lg, sizeof lg, "%s", getenv("YREMOTE_LOGIN"));
        char *c = strchr(lg, ':');
        *c = 0;
        app_login(lg, c + 1);
        memset(lg, 0, sizeof lg);
    }
    if (getenv("YREMOTE_HOST") && !A.by_service) app_hosting_set(true);
    if (getenv("YREMOTE_PAGE") && !strcmp(getenv("YREMOTE_PAGE"), "me")) A.page = PAGE_ME;
    if (getenv("YREMOTE_PAGE") && !strcmp(getenv("YREMOTE_PAGE"), "conn") && A.front >= 0) A.page = PAGE_CONN;
    if (getenv("YREMOTE_PAGE") && !strcmp(getenv("YREMOTE_PAGE"), "new")) A.page = PAGE_NEW;   /* (tests: the page shown first) */
    if (getenv("YREMOTE_NO_SIDEBAR")) A.sidebar = false;
    if (getenv("YREMOTE_TEST_CORNER")) A.stats_corner = true;   /* (tests: the details in the picture's corner) */   /* (tests: the sidebar folded away) */   /* (tests and demos: take connections from the start) */
    if (getenv("YREMOTE_CONNECT")) {                 /* (tests: "address:port key [access password]") */
        yb_snprintf(A.target, sizeof A.target, "%s", getenv("YREMOTE_CONNECT"));
        char *sp = strchr(A.target, ' ');
        if (sp) {
            *sp = 0;
            yb_snprintf(A.secret, sizeof A.secret, "%s", sp + 1);
            char *sp2 = strchr(A.secret, ' ');
            if (sp2) { *sp2 = 0; yb_snprintf(A.access, sizeof A.access, "%s", sp2 + 1); }
        }
        app_connect();
        if (getenv("YREMOTE_CONNECT2")) {   /* (tests: a second computer, "address:port key") */
            yb_snprintf(A.target, sizeof A.target, "%s", getenv("YREMOTE_CONNECT2"));
            char *sp = strchr(A.target, ' ');
            if (sp) { *sp = 0; yb_snprintf(A.secret, sizeof A.secret, "%s", sp + 1); }
            app_connect();
        }
    }
    app_tray_init();
    for (;;) {
        if (!cui_app_frame(app)) {
            if (app_tray_keep()) continue;   /* (the window closed: on in the tray, it can still be connected to) */
            break;
        }
        cui_ctx *ui = cui_app_ui(app);
        app_tray_frame();
        present_measure(app);
        for (int i = 0; i < CONNS_MAX; i++) {   /* (plans/11 T1: a tab's display once live; T2: since when) */
            conn_ui *c = &A.conns[i];
            if (!c->used) continue;
            bool live = c->state == YR_VS_LIVE;
            if (live && c->live_since <= 0) c->live_since = cui_time(cui_app_ui(app));
            if (!live && c->state != YR_VS_CONNECTING) c->live_since = 0;
            yr_display ds[YR_DISPLAYS_MAX];
            int cur = 0;
            int nd = live && c->want_display >= 0 && c->v ? yr_viewer_displays(c->v, ds, YR_DISPLAYS_MAX, &cur) : 0;
            if (c->want_display >= 0 && nd > c->want_display) {
                if (cur != c->want_display) yr_viewer_display(c->v, c->want_display);
                c->want_display = -1;
            } else if (nd > 0) c->want_display = -1;   /* (that display is not there now: the one shown, named as it is) */
            if (c->v) yr_viewer_volume(c->v, c->volume);
        }
        bool video = A.front >= 0 && A.conns[A.front].used && A.conns[A.front].state == YR_VS_LIVE;
        cui_app_set_low_latency(app, video && !getenv("YREMOTE_VSYNC"));   /* (a video in front: frames out as soon as drawn; YREMOTE_VSYNC: the A/B) */
        bool busy = A.host != NULL;
        for (int i = 0; i < CONNS_MAX; i++) busy |= A.conns[i].used;
        yr_keep_awake(busy);   /* (no App Nap while connected or hosting: the other side would drop us) */
        cui_vec2 sz = cui_app_size(app);
        static int test_step;   /* (tests: YREMOTE_TEST_CLICK: a move and a click in the middle of the picture once live) */
        if (getenv("YREMOTE_TEST_CLICK") && video && test_step < 200 && A.conns[A.front].view.last_rect.w > 0) {
            test_step++;
            cui_rect pr = A.conns[A.front].view.last_rect;
            float cx = pr.x + pr.w / 2, cy = pr.y + pr.h / 2;
            if (test_step == 60) cui_input_mouse_move(ui, cx, cy);
            if (test_step == 70) cui_input_mouse_move(ui, cx + 40, cy + 20);
            if (test_step == 80) cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
            if (test_step == 84) cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
        }
        static int wheel_step;   /* (tests: YREMOTE_TEST_WHEEL: the pointer in the middle, a notch every 30 frames, 2 down 2 up) */
        if (getenv("YREMOTE_TEST_WHEEL") && video && A.conns[A.front].view.last_rect.w > 0) {
            cui_rect pr = A.conns[A.front].view.last_rect;
            if (wheel_step == 0) cui_input_mouse_move(ui, pr.x + pr.w / 2, pr.y + pr.h / 2);
            if (++wheel_step % 30 == 0 && wheel_step > 60) cui_input_scroll(ui, 0, (wheel_step / 60) % 2 ? 1.0f : -1.0f);
            cui_request_wakeup(ui, 0.016f);
        }
        app_service_follow();
        if (A.demo) app_demo_frame();
        keygrab_follow();
        {   /* a viewer's prompt just opened: the window in front (also from the tray or the Dock), the system's eye on it */
            static bool asked;
            uv_mutex_lock(&A.prompt_lock);
            bool open = A.prompt_open && !A.prompt_done;
            uv_mutex_unlock(&A.prompt_lock);
            if (open && !asked) { cui_app_activate(app); yr_attention(); }
            asked = open;
        }
        app_window(ui, sz.x, sz.y);
        for (int i = 0; i < CONNS_MAX; i++) if (A.conns[i].used && A.conns[i].closing) app_conn_close(i);   /* (after the frame that drew it) */
        /* the clipboard: what came in set here (the UI thread), what changed here sent out (twice a second) */
        uv_mutex_lock(&CLIP.lock);
        char *in = CLIP.pending;
        size_t in_len = CLIP.pending_len;
        CLIP.pending = NULL;
        uv_mutex_unlock(&CLIP.lock);
        if (in && A.clip_on) CLIP.ours = CLIP.seen = yr_clip_set_text(in, in_len);
        free(in);
        clip_apply_files_and_image();
        uint64_t now = yr_now_us();
        if (now - CLIP.last_poll > 500000u) {
            CLIP.last_poll = now;
            int64_t n = yr_clip_count();
            if (n != CLIP.seen && !A.clip_on) CLIP.seen = CLIP.ours = n;   /* (off: what was copied meanwhile not sent later) */
            if (n != CLIP.seen) {
                CLIP.seen = n;
                static char text[YR_CLIP_INLINE + 1];
                bool other = n != CLIP.ours && clip_send_files_or_image();   /* (files or an image: not as text too) */
                int len = n != CLIP.ours && !other ? yr_clip_text(text, sizeof text) : -1;
                if (len > 0) {
                    if (A.host) yr_host_clip(A.host, text, (size_t)len);
                    if (A.front >= 0 && A.conns[A.front].used && A.conns[A.front].v && A.conns[A.front].view.control)
                        yr_viewer_clip(A.conns[A.front].v, text, (size_t)len);
                }
            }
        }
        static uint64_t last_cursor;
        static bool host_sent;   /* (tests: a file to the viewer watching here once it is there) */
        if (!host_sent && getenv("YREMOTE_HOST_SEND_FILE") && A.host && A.viewers > 0)
            host_sent = yr_host_send_file(A.host, getenv("YREMOTE_HOST_SEND_FILE")) != 0;
        static bool test_sent;   /* (tests: a file to the computer in front once it is live) */
        if (!test_sent && getenv("YREMOTE_SEND_FILE") && A.front >= 0 && A.conns[A.front].used && A.conns[A.front].state == YR_VS_LIVE)
            test_sent = yr_viewer_send_file(A.conns[A.front].v, getenv("YREMOTE_SEND_FILE")) != 0;
        if (A.host && now - last_cursor > 100000u) {   /* (the pointer's kind, ten times a second, while hosting) */
            last_cursor = now;
            yr_host_cursor(A.host, yr_cursor_kind());
        }
        cui_request_wakeup(ui, A.host ? 0.1f : 0.5f);   /* (the polls need a frame now and then) */
        /* (tests and design work: YREMOTE_SHOT=<file.png>: the window YREMOTE_SHOT_S seconds in (1.5), then quit) */
        static double shot_t0;
        const char *shot = getenv("YREMOTE_SHOT");
        double shot_at = getenv("YREMOTE_SHOT_S") ? atof(getenv("YREMOTE_SHOT_S")) : 1.5;
        if (shot && *shot && !shot_t0) shot_t0 = cui_time(ui);
        if (shot && *shot) cui_request_wakeup(ui, 0.1f);
        if (shot && *shot && cui_time(ui) - shot_t0 >= shot_at && shot_t0 > 0) {
            shot_t0 = -1;
            const cui_draw_data *dd = cui_get_draw_data(ui);
            int w = dd->width_px, h = dd->height_px;
            unsigned char *px = malloc((size_t)w * (size_t)h * 4);
            if (px && cui_app_screenshot(app, px, w, h)) cui_write_png(shot, px, w, h, w * 4);
            free(px);
            cui_app_quit(app);
        }
        frame_built_us = yr_now_us();   /* (the frame built: its present follows in cui_app_frame) */
    }
    for (int i = 0; i < CONNS_MAX; i++) app_conn_close(i);
    if (WK.started) {   /* (the worker ends within a second; an HTTP fetch at most its timeout) */
        uv_mutex_lock(&A.prompt_lock);
        WK.stop = true;
        uv_cond_signal(&WK.cv);
        uv_mutex_unlock(&A.prompt_lock);
        uv_thread_join(&WK.t);
    }
    app_hosting_set(false);
    if (A.svc) yr_node_close(A.svc);
    app_tray_close();
    yr_keygrab_stop();
    cui_app_destroy(app);
    return 0;
}
