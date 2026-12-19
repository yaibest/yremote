/* YRemote: the app (docs/design/app.md). One main window: a sidebar (this computer, the connections, connecting) and
 * a content page (the connected computer's picture, or the empty page). This computer takes connections in the
 * temporary mode (the program itself is the host: docs/design/host.md) behind a prompt for each one.
 *
 * Connecting: "address:port" + key (direct), or a number + a code when a platform config is at
 * ~/.yremote/platform.json (YREMOTE_DATA_DIR over ~/.yremote). */
#include "base/util.h"
#include "host/host.h"
#include "host/source.h"
#include "os/clipboard.h"
#include "os/cursor.h"
#include "os/font.h"
#include "os/fs.h"
#include "os/inject.h"
#include "os/net.h"
#include "os/time.h"
#include "os/wake.h"
#include "session/auth.h"
#include "proto/policy.h"
#include "service/conf.h"
#include "service/service.h"
#include "os/proc.h"
#include "os/svc.h"
#include "ui/remote_view.h"
#include "ui/strings.h"
#include "viewer/viewer.h"

#include <cui/cui.h>
#include <cui/cui_app.h>
#include <cui/cui_render.h>
#include <uv.h>

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CONNS_MAX 8                 /* computers connected to at once (architecture.md "上限") */
#define PROMPT_S 30                 /* a viewer's prompt not answered in this time: refused */

typedef struct {
    bool used;
    yr_viewer *v;
    char name[128];
    yr_remote_view view;
    int state;
    char why[96];
    char file_line[200];          /* the file going to it now, or the last one (under A.prompt_lock: the files thread) */
} conn_ui;

/* a file line from the files engine's thread (session/xfer.h), for the UI thread to show */
static void file_text(char *out, size_t cap, const yr_xfer_ev *e) {
    const char *n = e->name ? e->name : "";
    switch (e->kind) {
    case YR_XFER_SENDING:
    case YR_XFER_RECEIVING:
        yr_snprintf(out, cap, S(STR_FILE_SENDING), n, e->total ? (int)(e->done * 100 / e->total) : 0);
        break;
    case YR_XFER_SENT: yr_snprintf(out, cap, S(STR_FILE_SENT), n); break;
    case YR_XFER_RECEIVED: yr_snprintf(out, cap, S(STR_FILE_RECEIVED), n); break;
    default: yr_snprintf(out, cap, S(STR_FILE_FAILED), n, e->why ? e->why : ""); break;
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

#define CLIP_FILES_AUTO (100u << 20)   /* copied files sent by themselves up to this much in all (input.md: big ones not) */

/* a file event that is the clipboard's (any thread): kept for the UI thread; true when it was one */
static bool clip_file_came(const yr_xfer_ev *e) {
    if (!(e->flags & (YR_FILE_CLIP_IMAGE | YR_FILE_CLIP_FILES))) return false;
    if (e->kind != YR_XFER_RECEIVED || e->out || !e->path) return true;
    uv_mutex_lock(&CLIP.lock);
    if (e->flags & YR_FILE_CLIP_IMAGE) { free(CLIP.image_path); CLIP.image_path = yr_strndup(e->path, strlen(e->path)); }
    else {
        if (CLIP.files_done) {   /* (a new batch) */
            for (int i = 0; i < CLIP.nfiles; i++) free(CLIP.files[i]);
            CLIP.nfiles = 0;
            CLIP.files_done = false;
        }
        if (CLIP.nfiles < YR_CLIP_FILES_MAX) CLIP.files[CLIP.nfiles++] = yr_strndup(e->path, strlen(e->path));
        if (e->flags & YR_FILE_CLIP_LAST) CLIP.files_done = true;
    }
    uv_mutex_unlock(&CLIP.lock);
    yr_wake_ui();
    return true;
}


static void clip_came(void *u, const char *text, size_t len) {
    (void)u;
    uv_mutex_lock(&CLIP.lock);
    free(CLIP.pending);
    CLIP.pending = yr_strndup(text, len);
    CLIP.pending_len = len;
    uv_mutex_unlock(&CLIP.lock);
    yr_wake_ui();
}

static struct {
    char dir[1024];
    char *platform;
    size_t platform_len;
    /* this computer */
    bool hosting, hosting_was;
    bool by_service;              /* the service is installed: it hosts (host.md), the window only connects */
    char host_file[200];          /* the last file a viewer sent here (under prompt_lock) */
    yr_host *host;
    yr_source *source;
    char key[24], ip[64], host_err[160];
    int viewers;                    /* (any thread writes it: under prompt_lock) */
    /* the prompt for a viewer: the decider's thread waits for the person */
    uv_mutex_t prompt_lock;
    uv_cond_t prompt_cv;
    bool prompt_open;
    char prompt_who[160];
    unsigned prompt_answer;         /* YR_PERM_*: 0 refuse */
    bool prompt_done;
    /* connections */
    conn_ui conns[CONNS_MAX];
    int front;                      /* index into conns, -1 none */
    char target[128], secret[64], access[128];
    /* the access password of this computer: its salt and key (never the password), from <data>/access */
    bool has_pw;
    uint8_t pw_salt[YR_SALT], pw_key[YR_PWKEY];
    char new_pw[128];
    bool pw_short;
    char log_path[1100];
    bool sidebar;
} A;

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
    yr_snprintf(dir, sizeof dir, "%s/clipboard-out", A.dir);
    yr_mkdir(dir);
    yr_snprintf(p, sizeof p, "%s/clipboard-%d.png", dir, CLIP.out_n++ % 4);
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
        if (f && sz > 0 && sz <= (long long)YR_CLIP_IMAGE_MAX) {
            uint8_t *b = yr_malloc((size_t)sz);
            if (fread(b, 1, (size_t)sz, f) == (size_t)sz) CLIP.ours = CLIP.seen = yr_clip_set_image(b, (size_t)sz);
            free(b);
        }
        if (f) fclose(f);
        yr_remove(img);   /* (an image is not kept as a file) */
        free(img);
    }
    if (nf) {
        CLIP.ours = CLIP.seen = yr_clip_set_files(files, nf);
        for (int i = 0; i < nf; i++) free((char *)files[i]);
    }
}

/* ---- the data folder, the key ---- */

static void data_dir(void) {
    const char *d = getenv("YREMOTE_DATA_DIR");
    if (d && *d) yr_snprintf(A.dir, sizeof A.dir, "%s", d);
    else yr_snprintf(A.dir, sizeof A.dir, "%s/.yremote", getenv("HOME") ? getenv("HOME") : getenv("USERPROFILE") ? getenv("USERPROFILE") : ".");
    yr_mkdir(A.dir);
    char p[1100];
    yr_snprintf(p, sizeof p, "%s/platform.json", A.dir);
    FILE *f = yr_fopen(p, "rb");
    if (f) {
        A.platform = yr_malloc(65537);
        A.platform_len = fread(A.platform, 1, 65536, f);
        A.platform[A.platform_len] = 0;
        fclose(f);
    }
    /* this computer's direct key: made once, kept (0600) */
    yr_snprintf(p, sizeof p, "%s/direct-key", A.dir);
    f = yr_fopen(p, "rb");
    if (f) {
        size_t n = fread(A.key, 1, sizeof A.key - 1, f);
        A.key[n] = 0;
        fclose(f);
    }
    yr_snprintf(A.log_path, sizeof A.log_path, "%s/sessions.log", A.dir);
    yr_snprintf(p, sizeof p, "%s/access", A.dir);
    f = yr_fopen(p, "rb");
    if (f) {
        char hex[2 * (YR_SALT + YR_PWKEY) + 2] = "";
        size_t n = fread(hex, 1, sizeof hex - 1, f);
        fclose(f);
        A.has_pw = n >= 2 * (YR_SALT + YR_PWKEY) && yr_hex_get(hex, 2 * YR_SALT, A.pw_salt, YR_SALT) &&
                   yr_hex_get(hex + 2 * YR_SALT, 2 * YR_PWKEY, A.pw_key, YR_PWKEY);
    }
    if (strlen(A.key) < 12) {
        static const char abc[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
        uint8_t r[12];
        yr_random(r, sizeof r);
        for (int i = 0; i < 12; i++) A.key[i] = abc[r[i] % (sizeof abc - 1)];
        A.key[12] = 0;
        char tmp[1100];
        yr_snprintf(tmp, sizeof tmp, "%s.tmp", p);
        f = yr_fopen(tmp, "wb");
        if (f) { fputs(A.key, f); fclose(f); yr_chmod_private(tmp); yr_rename(tmp, p); }   /* (written aside, then renamed) */
    }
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
    yr_snprintf(A.prompt_who, sizeof A.prompt_who, "%s%s%s", h->name[0] ? h->name : peer, h->name[0] ? " · " : "",
                h->name[0] ? peer : "");
    yr_wake_ui();
    uint64_t until = yr_now_us() + (uint64_t)PROMPT_S * 1000000u;
    while (!A.prompt_done && yr_now_us() < until) uv_cond_timedwait(&A.prompt_cv, &A.prompt_lock, 250000000ull);
    unsigned grant = A.prompt_done ? A.prompt_answer : 0;
    A.prompt_open = false;
    uv_cond_broadcast(&A.prompt_cv);
    uv_mutex_unlock(&A.prompt_lock);
    yr_wake_ui();
    return grant;
}

static void host_file(void *u, const yr_xfer_ev *e) {
    (void)u;
    if (clip_file_came(e) && (e->flags & YR_FILE_CLIP_IMAGE)) return;   /* (an image: no file line) */
    uv_mutex_lock(&A.prompt_lock);
    file_text(A.host_file, sizeof A.host_file, e);
    uv_mutex_unlock(&A.prompt_lock);
    yr_wake_ui();
}

static void host_viewers(void *u, int n) {
    (void)u;
    uv_mutex_lock(&A.prompt_lock);
    A.viewers = n;
    uv_mutex_unlock(&A.prompt_lock);
    if (!n) yr_inject_release_all();   /* (the last viewer gone: nothing it pressed stays down) */
    yr_wake_ui();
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

static void hosting_set(bool on) {
    if (on && !A.host) {
        yr_host_cfg c;
        memset(&c, 0, sizeof c);
        static char ndir[1100], name[128];
        yr_snprintf(ndir, sizeof ndir, "%s/host-npf", A.dir);
        static uint8_t psk[32];
        yr_node_psk_from(A.key, psk);
        c.node.data_dir = ndir;
        c.node.direct_port = YR_DIRECT_PORT;
        c.node.psk = psk;
        c.node.app_name = "yremote";
        yr_host_name(name, sizeof name);
        c.name = name;
        if (!A.source) A.source = yr_source_screen();
        c.source = A.source;
        c.hooks.decide = host_decide;
        c.hooks.viewers = host_viewers;
        c.hooks.inject = host_inject;
        c.hooks.clip = clip_came;
        c.hooks.file = host_file;
        c.has_password = A.has_pw;
        memcpy(c.pw_salt, A.pw_salt, sizeof c.pw_salt);
        memcpy(c.pw_key, A.pw_key, sizeof c.pw_key);
        c.log_path = A.log_path;
        yr_inject_allowed(true);   /* (macOS: Accessibility, asked once; viewing works without it) */
        c.fec = 1;
        A.host = yr_host_open(&c, A.host_err, sizeof A.host_err);
        if (A.host) A.host_err[0] = 0;
        yr_local_ipv4(A.ip, sizeof A.ip);
    } else if (!on && A.host) {
        yr_host_close(A.host);
        A.host = NULL;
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
    yr_wake_ui();
}

static void conn_file(void *u, const yr_xfer_ev *e) {
    conn_ui *c = u;
    if (clip_file_came(e) && (e->flags & YR_FILE_CLIP_IMAGE)) return;
    uv_mutex_lock(&A.prompt_lock);
    file_text(c->file_line, sizeof c->file_line, e);
    uv_mutex_unlock(&A.prompt_lock);
    yr_wake_ui();
}

static void conn_cursor(void *u, int kind) {
    conn_ui *c = u;
    c->view.cursor_kind = kind;
    yr_wake_ui();
}

static void conn_state(void *u, int st, const char *why) {
    conn_ui *c = u;
    c->state = st;   /* (an int: read by the UI, written here: a torn read shows an old state for a frame) */
    yr_snprintf(c->why, sizeof c->why, "%s", why ? why : "");
    yr_wake_ui();
}

/* CUI's key hook: keys go to the computer in front while its picture has the focus */
static bool on_key(void *u, int code, bool down, int mods) {
    (void)u;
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

static void front_set(int i) {
    if (A.front >= 0 && A.front != i && A.conns[A.front].used && A.conns[A.front].view.focused) {
        A.conns[A.front].view.focused = false;
        yr_remote_view_release(&A.conns[A.front].view);
    }
    for (int k = 0; k < CONNS_MAX; k++) {
        if (!A.conns[k].used || !A.conns[k].v) continue;
        yr_view v = { 0, 0, 0, true, k != i };
        yr_viewer_view(A.conns[k].v, &v);   /* (not in front: paused, app.md "同时连多台") */
    }
    A.front = i;
}

static void connect_to(void) {
    int slot = -1;
    for (int i = 0; i < CONNS_MAX && slot < 0; i++) if (!A.conns[i].used) slot = i;
    if (slot < 0 || !A.target[0]) return;
    conn_ui *c = &A.conns[slot];
    memset(c, 0, sizeof *c);
    yr_remote_view_init(&c->view);
    c->used = true;
    yr_snprintf(c->name, sizeof c->name, "%s", A.target);
    yr_viewer_cfg vc;
    memset(&vc, 0, sizeof vc);
    static char vdir[CONNS_MAX][1100];
    yr_snprintf(vdir[slot], sizeof vdir[slot], "%s/view-npf-%d", A.dir, slot);
    vc.node.data_dir = vdir[slot];
    vc.node.app_name = "yremote";
    static char hostbuf[CONNS_MAX][128];
    static uint8_t psk[CONNS_MAX][32];
    char *colon = strrchr(A.target, ':');
    if (colon) {   /* direct: address:port + key */
        yr_snprintf(hostbuf[slot], sizeof hostbuf[slot], "%.*s", (int)(colon - A.target), A.target);
        vc.direct_host = hostbuf[slot];
        vc.direct_port = (uint16_t)atoi(colon + 1);
        yr_node_psk_from(A.secret, psk[slot]);
        vc.psk = psk[slot];
    } else {       /* the platform: a number + a code */
        vc.node.platform_json = A.platform;
        vc.node.platform_len = A.platform_len;
        vc.number = strtoull(A.target, NULL, 10);
        vc.password = A.secret;
    }
    static char me[128];
    yr_host_name(me, sizeof me);
    vc.name = me;
    static char access[CONNS_MAX][128];
    yr_snprintf(access[slot], sizeof access[slot], "%s", A.access);
    vc.access_password = access[slot][0] ? access[slot] : NULL;
    vc.want = YR_PERM_VIEW | YR_PERM_CONTROL | YR_PERM_CLIP | YR_PERM_FILE | YR_PERM_AUDIO;
    vc.play_audio = true;
    vc.hooks.file = conn_file;
    vc.hooks.picture = conn_picture;
    vc.hooks.state = conn_state;
    vc.hooks.welcome = conn_welcome;
    vc.hooks.clip = clip_came;
    vc.hooks.cursor = conn_cursor;
    vc.hooks.u = c;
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
    if (!c->v) { c->state = YR_VS_CLOSED; yr_snprintf(c->why, sizeof c->why, "%s", err); }
    front_set(slot);
    A.secret[0] = 0;   /* (a code is used once) */
}

static void conn_close(int i) {
    conn_ui *c = &A.conns[i];
    if (!c->used) return;
    if (c->v) yr_viewer_close(c->v);
    yr_remote_view_free(&c->view, cui_app_ui(NULL));
    c->used = false;
    if (A.front == i) {
        A.front = -1;
        for (int k = 0; k < CONNS_MAX; k++) if (A.conns[k].used) { front_set(k); break; }
    }
}

/* ---- the window ---- */

static const char *path_text(int p) {
    return p == YR_PATH_P2P ? S(STR_PATH_P2P) : p == YR_PATH_UDP_RELAY ? S(STR_PATH_RELAY) : p == YR_PATH_WS_RELAY ? S(STR_PATH_WS)
         : S(STR_PATH_NONE);
}

static const char *state_text(const conn_ui *c) {
    switch (c->state) {
    case YR_VS_CONNECTING: return S(STR_CONNECTING);
    case YR_VS_ASKING: return S(STR_ASKING);
    case YR_VS_REFUSED: return S(STR_REFUSED);
    case YR_VS_CLOSED: return S(STR_CLOSED);
    default: return "";
    }
}

static void sidebar(cui_ctx *ui) {
    cui_column(ui, .width = CUI_PX(280), .height = CUI_FILL, .pad = 16, .gap = 12) {
        cui_heading(ui, S(STR_THIS_COMPUTER), 3);
        if (A.by_service) cui_text(ui, S(STR_BY_SERVICE));   /* (the service hosts: the window does not too) */
        bool on = A.hosting;
        if (!A.by_service) cui_switch(ui, S(STR_HOSTING), &on);
        if (on != A.hosting) hosting_set(on);
        if (A.hosting) {
            char line[256];
            yr_snprintf(line, sizeof line, "%s  %s:%d", S(STR_ADDRESS), A.ip[0] ? A.ip : "127.0.0.1", YR_DIRECT_PORT);
            cui_text(ui, line);
            yr_snprintf(line, sizeof line, "%s  %s", S(STR_KEY), A.key);
            cui_text(ui, line);
            uv_mutex_lock(&A.prompt_lock);
            int n = A.viewers;
            uv_mutex_unlock(&A.prompt_lock);
            if (n) { yr_snprintf(line, sizeof line, S(STR_BEING_VIEWED), n); cui_text(ui, line); }
            uv_mutex_lock(&A.prompt_lock);
            char fl[200];
            yr_snprintf(fl, sizeof fl, "%s", A.host_file);
            uv_mutex_unlock(&A.prompt_lock);
            if (fl[0]) cui_secondary(ui, fl);
            if (n && A.front < 0) cui_secondary(ui, S(STR_DROP_TO_VIEWER));
        } else if (A.host_err[0]) cui_secondary(ui, A.host_err);
        cui_text(ui, S(STR_ACCESS_PW));
        if (A.has_pw) {
            cui_secondary(ui, S(STR_PW_ON));
            if (cui_button(ui, S(STR_CLEAR))) {
                char p[1100];
                yr_snprintf(p, sizeof p, "%s/access", A.dir);
                remove(p);
                A.has_pw = false;
                if (A.hosting) { hosting_set(false); hosting_set(true); }
            }
        } else {
            cui_row(ui, .gap = 8, .width = CUI_FILL) {
                cui_input(ui, "newpw", A.new_pw, sizeof A.new_pw, .placeholder = S(STR_PW_SHORT), .width = CUI_FILL, .password = true);
                if (cui_button(ui, S(STR_SET))) {
                    A.pw_short = strlen(A.new_pw) < YR_PW_MIN;
                    if (!A.pw_short) {
                        yr_conf pc;
                        memset(&pc, 0, sizeof pc);
                        if (yr_conf_set_password(A.dir, A.new_pw, strlen(A.new_pw), &pc)) {
                            memcpy(A.pw_salt, pc.pw_salt, sizeof A.pw_salt);
                            memcpy(A.pw_key, pc.pw_key, sizeof A.pw_key);
                            A.has_pw = true;
                        }
                        memset(A.new_pw, 0, sizeof A.new_pw);
                        if (A.hosting) { hosting_set(false); hosting_set(true); }
                    }
                }
            }
            if (A.pw_short) cui_secondary(ui, S(STR_PW_SHORT));
        }
        cui_separator(ui);
        cui_heading(ui, S(STR_CONNECTED), 4);
        bool any = false;
        for (int i = 0; i < CONNS_MAX; i++) {
            conn_ui *c = &A.conns[i];
            if (!c->used) continue;
            any = true;
            yr_viewer_stats st;
            memset(&st, 0, sizeof st);
            if (c->v) yr_viewer_stats_get(c->v, &st);
            char sub[128];
            if (c->state == YR_VS_LIVE)
                yr_snprintf(sub, sizeof sub, "%s · %d ms", path_text(st.path), st.rtt_ms > 0 ? st.rtt_ms : 0);
            else yr_snprintf(sub, sizeof sub, "%s%s%s", state_text(c), c->why[0] ? " · " : "", c->why);
            cui_push_id_int(ui, i + 1);
            if (cui_list_item(ui, c->name, .subtitle = sub, .selected = i == A.front)) front_set(i);
            cui_pop_id(ui);
        }
        if (!any) cui_secondary(ui, S(STR_NONE_CONNECTED));
        cui_separator(ui);
        cui_heading(ui, S(STR_CONNECT_TO), 4);
        cui_input(ui, "target", A.target, sizeof A.target, .placeholder = S(STR_HOST_FIELD), .width = CUI_FILL);
        cui_input(ui, "secret", A.secret, sizeof A.secret, .placeholder = S(STR_KEY_FIELD), .width = CUI_FILL);
        cui_input(ui, "access", A.access, sizeof A.access, .placeholder = S(STR_PW_FIELD), .width = CUI_FILL, .password = true);
        if (cui_button(ui, S(STR_CONNECT), .variant = CUI_BUTTON_PRIMARY)) connect_to();
    }
}

static void content(cui_ctx *ui, float w, float h) {
    conn_ui *c = A.front >= 0 && A.conns[A.front].used ? &A.conns[A.front] : NULL;
    if (!c) {
        cui_column(ui, .width = CUI_PX(w), .height = CUI_PX(h), .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER, .gap = 8) {
            cui_heading(ui, S(STR_EMPTY_TITLE), 2);
            cui_secondary(ui, S(STR_EMPTY_BODY));
        }
        /* (nobody in front, someone watching this computer: files dropped go to them, files.md) */
        for (int i = 0; A.host && i < cui_dropped_file_count(ui); i++) yr_host_send_file(A.host, cui_dropped_file(ui, i));
        return;
    }
    yr_viewer_stats st;
    memset(&st, 0, sizeof st);
    if (c->v) yr_viewer_stats_get(c->v, &st);
    float bar = 36;
    cui_column(ui, .width = CUI_PX(w), .height = CUI_PX(h)) {
        cui_row(ui, .width = CUI_FILL, .height = CUI_PX(bar), .pad_x = 12, .gap = 12, .align = CUI_ALIGN_CENTER) {
            cui_text(ui, c->name);
            char line[256];
            if (c->state == YR_VS_LIVE)
            {
                /* (capture -> decoded holds only on one clock, this computer's own: two computers' clocks differ) */
                double tot = c->view.last_total_ms;
                if (tot > 0 && tot < 2000)
                    yr_snprintf(line, sizeof line, "%s · RTT %d ms · %.1f ms", path_text(st.path), st.rtt_ms > 0 ? st.rtt_ms : 0, tot);
                else yr_snprintf(line, sizeof line, "%s · RTT %d ms", path_text(st.path), st.rtt_ms > 0 ? st.rtt_ms : 0);
            }
            else yr_snprintf(line, sizeof line, "%s %s", state_text(c), c->why);
            cui_secondary(ui, line);
            uv_mutex_lock(&A.prompt_lock);
            char fl[200];
            yr_snprintf(fl, sizeof fl, "%s", c->file_line);
            uv_mutex_unlock(&A.prompt_lock);
            if (fl[0]) cui_secondary(ui, fl);
            cui_spacer(ui);
            if (cui_button(ui, c->view.fit ? S(STR_ACTUAL) : S(STR_FIT))) c->view.fit = !c->view.fit;
            if (cui_button(ui, S(STR_DISCONNECT))) { conn_close(A.front); return; }
        }
        c->view.dim = c->state != YR_VS_LIVE;
        yr_remote_view_build(ui, &c->view, w, h - bar);
        /* files dropped on the page: sent to this computer (transport.md: the files channel, behind the picture) */
        for (int i = 0; c->v && i < cui_dropped_file_count(ui); i++) yr_viewer_send_file(c->v, cui_dropped_file(ui, i));
    }
}

static void prompt(cui_ctx *ui) {
    uv_mutex_lock(&A.prompt_lock);
    bool open = A.prompt_open && !A.prompt_done;
    char who[160];
    yr_snprintf(who, sizeof who, "%s", A.prompt_who);
    uv_mutex_unlock(&A.prompt_lock);
    if (!open) return;
    bool show = true;
    unsigned answer = 0;
    bool answered = false;
    if (cui_dialog_begin(ui, S(STR_ASK_TITLE), &show, &(cui_dialog_opts){ .persistent = true, .no_close_button = true })) {
        char body[256];
        yr_snprintf(body, sizeof body, S(STR_ASK_BODY), who);
        cui_text(ui, body);
        cui_row(ui, .gap = 8, .justify = CUI_JUSTIFY_END, .width = CUI_FILL) {
            if (cui_button(ui, S(STR_REFUSE))) { answer = 0; answered = true; }
            if (cui_button(ui, S(STR_ALLOW))) { answer = YR_PERM_VIEW | YR_PERM_AUDIO; answered = true; }
            if (cui_button(ui, S(STR_ALLOW_CONTROL), .variant = CUI_BUTTON_PRIMARY)) {
                answer = YR_PERM_VIEW | YR_PERM_CONTROL | YR_PERM_CLIP | YR_PERM_FILE | YR_PERM_AUDIO;
                answered = true;
            }
        }
        cui_dialog_end(ui);
    }
    if (answered) {
        uv_mutex_lock(&A.prompt_lock);
        A.prompt_answer = answer;
        A.prompt_done = true;
        uv_cond_broadcast(&A.prompt_cv);
        uv_mutex_unlock(&A.prompt_lock);
    }
}

/* ---- the service's commands (host.md): --service, --agent, --install-service, --uninstall-service ---- */

#define SVC_NAME "yremote"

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
    yr_snprintf(p, sizeof p, "%s/%s.log", dir, name);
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
        yr_snprintf(d2, sizeof d2, "%s/yremote", home);
        yr_mkdir(d2);
        yr_snprintf(p, sizeof p, "%s/%s.log", d2, name);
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
        /* this user's identity, key, password and platform go to the service's folder (the number stays the same) */
        char user[1100], self[1024];
        const char *home = getenv("HOME") ? getenv("HOME") : getenv("USERPROFILE");
        yr_snprintf(user, sizeof user, "%s/.yremote", home ? home : ".");
        /* a folder already there with no service: anyone may have made it (ProgramData lets users): set aside, never
         * read (a planted access password or key would let them in) */
        if (yr_exists(dir) && !yr_svc_installed(SVC_NAME)) {
            char aside[1200];
            uint8_t r[4];
            yr_random(r, sizeof r);
            yr_snprintf(aside, sizeof aside, "%s.old-%02x%02x%02x%02x", dir, r[0], r[1], r[2], r[3]);
            if (yr_rename(dir, aside) != 0) { fprintf(stderr, "yremote: %s is there and cannot be set aside\n", dir); return 1; }
            fprintf(stderr, "yremote: the folder that was there is now %s\n", aside);
        }
        if (yr_dir_lock_system(dir) != 0) { fprintf(stderr, "yremote: cannot make %s for the system only\n", dir); return 1; }
        if (yr_exists(user) && yr_copy_tree(user, dir, 1) != 0) fprintf(stderr, "yremote: some of %s was not copied to %s\n", user, dir);
        if (!yr_self_path(self, sizeof self) || !yr_svc_install(SVC_NAME, "YRemote", self, err, sizeof err)) {
            fprintf(stderr, "yremote: cannot install the service: %s\n", err);
            return 1;
        }
        printf("yremote: the service is installed (%s)\n", dir);
        return 0;
    }
    if (!strcmp(cmd, "--uninstall-service")) {
        if (!yr_svc_uninstall(SVC_NAME, err, sizeof err)) { fprintf(stderr, "yremote: %s\n", err); return 1; }
        printf("yremote: the service is removed (its folder %s is kept)\n", dir);
        return 0;
    }
    return -1;
}

int main(int argc, char **argv) {
    int sc = service_command(argc, argv);
    if (sc >= 0) return sc;
    strings_init();
    data_dir();
    uv_mutex_init(&A.prompt_lock);
    uv_mutex_init(&CLIP.lock);
    CLIP.seen = CLIP.ours = yr_clip_count();   /* (what was copied before the start is not sent) */
    uv_cond_init(&A.prompt_cv);
    A.front = -1;
    A.sidebar = true;
    cui_app *app = cui_app_create(&(cui_app_desc){ .title = S(STR_APP), .width = 1280, .height = 800, .min_width = 900,
                                                   .min_height = 560, .renderer = CUI_RENDERER_GPU, .follow_system_theme = true });
    if (!app) return 1;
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
    A.by_service = yr_svc_installed(SVC_NAME);
    if (getenv("YREMOTE_HOST") && !A.by_service) hosting_set(true);   /* (tests and demos: take connections from the start) */
    if (getenv("YREMOTE_CONNECT")) {                 /* (tests: "address:port key [access password]") */
        yr_snprintf(A.target, sizeof A.target, "%s", getenv("YREMOTE_CONNECT"));
        char *sp = strchr(A.target, ' ');
        if (sp) {
            *sp = 0;
            yr_snprintf(A.secret, sizeof A.secret, "%s", sp + 1);
            char *sp2 = strchr(A.secret, ' ');
            if (sp2) { *sp2 = 0; yr_snprintf(A.access, sizeof A.access, "%s", sp2 + 1); }
        }
        connect_to();
    }
    while (cui_app_frame(app)) {
        cui_ctx *ui = cui_app_ui(app);
        bool video = A.front >= 0 && A.conns[A.front].used && A.conns[A.front].state == YR_VS_LIVE;
        cui_app_set_low_latency(app, video);   /* (a video in front: frames out as soon as drawn) */
        bool busy = A.host != NULL;
        for (int i = 0; i < CONNS_MAX; i++) busy |= A.conns[i].used;
        yr_keep_awake(busy);   /* (no App Nap while connected or hosting: the other side would drop us) */
        cui_vec2 sz = cui_app_size(app);
        static int test_step;   /* (tests: YREMOTE_TEST_CLICK: a move and a click in the middle of the picture once live) */
        if (getenv("YREMOTE_TEST_CLICK") && video && test_step < 200) {
            test_step++;
            float cx = (sz.x + 280) / 2, cy = sz.y / 2;
            if (test_step == 60) cui_input_mouse_move(ui, cx, cy);
            if (test_step == 70) cui_input_mouse_move(ui, cx + 40, cy + 20);
            if (test_step == 80) cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
            if (test_step == 84) cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
        }
        cui_row(ui, .width = CUI_FILL, .height = CUI_FILL) {
            if (A.sidebar) {
                sidebar(ui);
                cui_separator(ui);
            }
            content(ui, sz.x - (A.sidebar ? 281 : 0), sz.y);
        }
        prompt(ui);
        /* the clipboard: what came in set here (the UI thread), what changed here sent out (twice a second) */
        uv_mutex_lock(&CLIP.lock);
        char *in = CLIP.pending;
        size_t in_len = CLIP.pending_len;
        CLIP.pending = NULL;
        uv_mutex_unlock(&CLIP.lock);
        if (in) { CLIP.ours = CLIP.seen = yr_clip_set_text(in, in_len); free(in); }
        clip_apply_files_and_image();
        uint64_t now = yr_now_us();
        if (now - CLIP.last_poll > 500000u) {
            CLIP.last_poll = now;
            int64_t n = yr_clip_count();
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
        if (cui_shortcut(ui, CUI_MOD_PRIMARY | CUI_MOD_SHIFT, CUI_KEY_S)) A.sidebar = !A.sidebar;
        static int shot_frames;   /* (tests and design work: YREMOTE_SHOT=<file.png>: the window after 90 frames, then quit) */
        const char *shot = getenv("YREMOTE_SHOT");
        if (shot && *shot && ++shot_frames == 90) {
            const cui_draw_data *dd = cui_get_draw_data(ui);
            int w = dd->width_px, h = dd->height_px;
            unsigned char *px = malloc((size_t)w * (size_t)h * 4);
            if (px && cui_app_screenshot(app, px, w, h)) cui_write_png(shot, px, w, h, w * 4);
            free(px);
            cui_app_quit(app);
        }
    }
    for (int i = 0; i < CONNS_MAX; i++) conn_close(i);
    hosting_set(false);
    cui_app_destroy(app);
    return 0;
}
