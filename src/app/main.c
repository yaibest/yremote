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
#include "yremote/os/power.h"
#include "yremote/os/time.h"
#include "yremote/os/desk.h"
#include "yremote/session/auth.h"
#include "yremote/proto/policy.h"
#include "yremote/service/conf.h"
#include "yremote/service/service.h"
#include "yremote/os/spawn.h"
#include "yremote/os/progdir.h"
#include "yremote/os/svc.h"
#include "yremote/os/admin.h"
#include "yremote/os/keygrab.h"
#include "app/app.h"
#include "app/ident.h"
#include "yremote/service/user_host.h"
#include "base/sha256.h"
#include "yremote/os/capture.h"
#include "yremote/os/fetch.h"
#include "yremote/proto/lists.h"
#include "yremote/proto/npipe.h"
#include "yremote/proto/platform.h"
#include "yremote/proto/recent.h"
#include "yremote/ui/remote_view.h"
#include "app/strings.h"
#include "yremote/ui/desk_words.h"
#include "yremote/viewer/viewer.h"

#include <cui/cui.h>
#include <cui/cui_app.h>
#include <cui/cui_render.h>
#include <ykit/i18n.h>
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
#ifdef __APPLE__
#include <objc/message.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

yr_app A;

void app_copy_text(const char *text) { yr_desk_copy_text(&A.desk, text); }

/* the desk's clipboard, also this computer's viewers' (YRemote's host side) */
static void desk_clip_out(void *u, const char *text, size_t len) { (void)u; if (A.host) yr_host_clip(A.host, text, len); }
static void clip_came(void *u, const char *text, size_t len) { (void)u; yr_desk_clip_text(&A.desk, text, len); }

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
    yb_snprintf(p, sizeof p, "%s/records.jsonl", A.dir);
    A.records = yr_records_open(p);
    yr_conf_access_load(A.dir, &A.acc, &A.pw_old);
    if (strlen(A.key) < 12) key_make();
    plat_meta();
    {
        static char lj[YR_LIST_FILE_MAX + 1];
        long ln = file_get("trusted.json", lj, sizeof lj);
        if (ln > 0) yr_trust_parse(lj, (size_t)ln, A.trusted, TRUST_MAX, &A.ntrusted);
        int kept = 0;   /* (rows from before a device was known by its key: by number, never matched again) */
        for (int i = 0; i < A.ntrusted; i++) if (strlen(A.trusted[i].peer) == YR_DEV_ID - 1) A.trusted[kept++] = A.trusted[i];
        A.ntrusted = kept;
        memset(lj, 0, sizeof lj);
    }
    {   /* the key mapping (its parser takes any bytes: fuzz_keymap) */
        static char km[YR_KEYMAP_FILE_MAX + 1];
        yr_keymap_init(&A.keymap);
        A.keymap.preset = YR_KM_AUTO;   /* (none kept yet: Ctrl+C copies on a Mac, ⌘C on a PC; a kept file says its own) */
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

static unsigned host_decide(void *u, const yr_hello *h, const yr_caller *who) {
    (void)u;
#ifndef NDEBUG   /* (a test build only: no prompt) */
    if (getenv("YREMOTE_AUTO_ALLOW")) return YR_PERM_VIEW | YR_PERM_CONTROL;
#endif
    uv_mutex_lock(&A.prompt_lock);
    while (A.prompt_open) uv_cond_wait(&A.prompt_cv, &A.prompt_lock);   /* (one prompt at a time) */
    A.prompt_open = true;
    A.prompt_done = false;
    A.prompt_answer = 0;
    /* (direct: what it calls itself is all there is, nothing to trust it by later) */
    if (who->direct) SF(A.prompt_who, sizeof A.prompt_who, STR_ask_direct, KIT_TS("name", h->name[0] ? h->name : "?"));
    else yb_snprintf(A.prompt_who, sizeof A.prompt_who, "%s%s%s", h->name, h->name[0] ? " · " : "", who->name);
    yb_snprintf(A.prompt_peer, sizeof A.prompt_peer, "%s", who->direct ? "" : who->id);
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
static unsigned host_trusted(void *u, const yr_caller *who) {
    (void)u;
    unsigned perms = 0;
    uv_mutex_lock(&A.prompt_lock);
    for (int i = 0; i < A.ntrusted && !perms; i++) if (!strcmp(A.trusted[i].peer, who->id)) perms = A.trusted[i].perms | YR_PERM_VIEW;
    uv_mutex_unlock(&A.prompt_lock);
    return perms;
}

static void host_file(void *u, const yr_xfer_ev *e) {
    (void)u;
    if (e->flags & YR_FILE_CLIP_IMAGE) return;   /* (an image: no file line; the user's process put it on the clipboard) */
    uv_mutex_lock(&A.prompt_lock);
    yr_desk_file_text(A.host_file, sizeof A.host_file, e);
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
static void host_inject(void *u, const yr_input *e) { (void)u; yr_host_inject(e); }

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
        c.access = A.acc;
        c.records = A.records;
        c.mark = !getenv("YREMOTE_TEST_SOURCE");   /* (tests: nothing over the person's screen) */
        static char limits[1100];
        yb_snprintf(limits, sizeof limits, "%s/access-limits", A.dir);
        c.limits_path = limits;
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

/* ---- connecting: the sessions are the desk's (libyremote's yr_desk, ui/desk.h) ---- */

/* a key here (CUI's key hook, or the desk's grab): the settings recording a pair, else the desk's */
static bool km_key(void *u, int code, bool down, int mods) {
    (void)u; (void)mods;
    if (!A.km_capture) return false;
    uint16_t us = yr_remote_view_usage(code);   /* (the settings' "record": the key to change, then what it is sent as; every key taken) */
    if (down && us) {
        if (A.km_capture == 1) { A.km_from = us; A.km_capture = 2; }
        else { if (yr_keymap_add(&A.keymap, A.km_from, us)) app_keymap_save(); A.km_capture = 0; }
        yb_wake_ui();
    }
    return true;
}
static bool km_grab(void *u) { (void)u; return A.km_capture != 0; }
static bool on_key(void *u, int code, bool down, int mods) { (void)u; return yr_desk_key(&A.desk, code, down, mods); }

void app_keymap_save(void) {
    char t[YR_KEYMAP_FILE_MAX];
    size_t n = yr_keymap_write(&A.keymap, t, sizeof t);
    if (n) file_put("keymap.txt", t, false);
}
static void desk_keymap_changed(void *u) { (void)u; app_keymap_save(); }

void app_front_set(int i) { yr_desk_front_set(&A.desk, i); }

/* the desk's hooks: what is YRemote's own */
static void desk_title(void *u, const yr_desk_conn *c, char *out, size_t cap) {
    (void)u;
    const char *note = yr_cards_note(&A.cards, c->target);
    uv_mutex_lock(&A.desk.lock);
    yb_snprintf(out, cap, "%s", note[0] ? note : c->name);
    uv_mutex_unlock(&A.desk.lock);
}
static void desk_new_device(void *u) { (void)u; A.page = PAGE_NEW; A.focus_target = true; }
/* the ended card's "connect again": where it is, with its tabs, when it was connected before (its keys are pinned, the
 * direct key and the access password are the slot's); else, or when they are what was wrong, the form with the target in it */
static void desk_try_again(void *u, int slot) {
    (void)u;
    const yr_desk_conn *c = &A.desk.conns[slot];
    if (c->was_live && strcmp(c->why, "password") && strcmp(c->why, "locked") && strcmp(c->why, "impostor")) {
        yr_desk_reopen(&A.desk, slot, c->relayed);
        return;
    }
    yb_snprintf(A.target, sizeof A.target, "%s", A.desk.conns[slot].target);
    yr_desk_close_later(&A.desk, slot);
    A.page = PAGE_NEW;
    A.focus_secret = true;
}
static void desk_front(void *u, int slot) { (void)u; (void)slot; A.page = PAGE_CONN; }
static void desk_closed(void *u, int slot) {
    (void)u;
    memset(&A.cx[slot], 0, sizeof A.cx[slot]);
    if (A.desk.front < 0 && A.page == PAGE_CONN) A.page = PAGE_HOME;
}
static void desk_rename(void *u, int slot) { (void)u; app_rename_session(slot); }
static void desk_home(void *u) { (void)u; A.page = PAGE_HOME; }
/* (the service installed: its one instance of this computer does the connecting, architecture.md; not reachable: this
 * window's own) */
static yr_viewer *desk_open_viewer(void *u, yr_viewer_cfg *vc, char *err, size_t cap) {
    (void)u;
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

/* the ports opened towards other computers: <data>/forwards.json */
static int ports_read(yr_ports_kept *l) {
    static char text[YR_LIST_FILE_MAX + 1];
    int n = 0;
    long len = file_get("forwards.json", text, sizeof text);
    if (len > 0) yr_ports_parse(text, (size_t)len, l, YR_PORTS_TARGETS, &n);
    return n;
}
static void desk_ports_load(void *u, yr_ports_kept *k) {
    (void)u;
    static yr_ports_kept l[YR_PORTS_TARGETS];
    int n = ports_read(l);
    for (int i = 0; i < n; i++) if (!strcmp(l[i].target, k->target)) { *k = l[i]; return; }
}
static void desk_ports_save(void *u, const yr_ports_kept *k) {
    (void)u;
    static yr_ports_kept l[YR_PORTS_TARGETS];
    static char json[YR_LIST_FILE_MAX];
    int n = yr_ports_put(l, ports_read(l), YR_PORTS_TARGETS, k);
    if (yr_ports_json(l, n, json, sizeof json)) file_put("forwards.json", json, true);   /* (true: what this person reaches is nobody else's) */
}

/* the resolutions chosen for other computers' displays: <data>/resolutions.json */
static void desk_dmodes_load(void *u, char *out, size_t cap) {
    (void)u;
    if (file_get("resolutions.json", out, cap) <= 0) out[0] = 0;
}
static void desk_dmodes_save(void *u, const char *json) { (void)u; file_put("resolutions.json", json, false); }

void app_desk_init(void) {
    yr_desk_host h;
    memset(&h, 0, sizeof h);
    h.version = YR_DESK_HOST_VERSION;
    h.features = YR_DESK_F_ALL | YR_DESK_F_FILES | YR_DESK_F_TERM | YR_DESK_F_PORTS | YR_DESK_F_RECORD | YR_DESK_F_POWER;
    h.keymap = &A.keymap;
    h.keymap_changed = desk_keymap_changed;
    h.sidebar = &A.sidebar;
    h.title = desk_title;
    h.paint = app_demo_paint;
    h.new_device = desk_new_device;
    h.try_again = desk_try_again;
    h.open_viewer = desk_open_viewer;
    h.front_changed = desk_front;
    h.closed = desk_closed;
    h.rename = desk_rename;
    h.home = desk_home;
    h.clip_out = desk_clip_out;
    h.clip_dir = A.dir;
    h.key_first = km_key;
    h.grab_wanted = km_grab;
    h.ports_load = desk_ports_load;
    h.ports_save = desk_ports_save;
    h.dmodes_load = desk_dmodes_load;
    h.dmodes_save = desk_dmodes_save;
    yr_desk_init(&A.desk, &h);
}

void app_connect(void) {
    if (!A.target[0]) return;
    yr_viewer_cfg vc;
    memset(&vc, 0, sizeof vc);
    char tname[128], dir[1100];   /* (the target as a folder's name: what is not a letter, a digit, '.' or '-' becomes '_') */
    yb_snprintf(tname, sizeof tname, "%s", A.target);
    for (char *q = tname; *q; q++) if (!((*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || *q == '.' || *q == '-')) *q = '_';
    yb_snprintf(dir, sizeof dir, "%s/view-%s", A.dir, tname);
    vc.node.data_dir = dir;
    vc.node.relays_only = getenv("YREMOTE_RELAYS_ONLY") != NULL;   /* (tests: the relay's path, never punched) */
    vc.node.app_name = "yremote";
    char host[128];
    uint8_t psk[32];
    char *colon = strrchr(A.target, ':');
    if (colon) {   /* direct: address:port + key */
        yb_snprintf(host, sizeof host, "%.*s", (int)(colon - A.target), A.target);
        vc.direct_host = host;
        vc.direct_port = (uint16_t)atoi(colon + 1);
        yr_node_psk_from(A.secret, psk);
        vc.psk = psk;
    } else {       /* the platform: a number + a code */
        vc.node.platform_json = A.platform;
        vc.node.platform_len = A.platform_len;
        vc.number = strtoull(A.target, NULL, 10);
        vc.password = A.secret;
    }
    static char me[128];
    yr_host_name(me, sizeof me);
    vc.name = me;
    char access[128];
    if (A.access[0]) yb_snprintf(access, sizeof access, "%s", A.access);
    else app_secret_get(app_pw_name(A.target), access, sizeof access);
    vc.access_password = access[0] ? access : NULL;
    vc.want = YR_PERM_ALL | YR_PERM_TOOLS;   /* (the host gives what it is set to: security.md) */
    vc.play_audio = true;
    bool remember = A.remember && A.access[0], save_card = A.save_card_now;
    bool remember_key = colon && A.remember_key && A.secret[0];
    char secret[sizeof A.secret];
    yb_snprintf(secret, sizeof secret, "%s", A.secret);
    A.remember_key = A.save_card_now = false;   /* (this time's choice: the next target starts without it) */
    unsigned tab = A.open_tab && !strcmp(A.open_tab_for, A.target) ? A.open_tab : YR_DTAB_PIC;
    A.open_tab = 0;
    int slot = yr_desk_open_tab(&A.desk, &vc, A.target, A.target, tab);
    if (slot >= 0) {
        memset(&A.cx[slot], 0, sizeof A.cx[slot]);
        if (remember) yb_snprintf(A.cx[slot].save_pw, sizeof A.cx[slot].save_pw, "%s", A.access);
        if (remember_key) yb_snprintf(A.cx[slot].save_key, sizeof A.cx[slot].save_key, "%s", secret);
        A.cx[slot].save_card = save_card;
    }
    memset(secret, 0, sizeof secret);
    memset(psk, 0, sizeof psk);
    memset(access, 0, sizeof access);
    A.secret[0] = 0;   /* (a code is used once) */
    memset(A.access, 0, sizeof A.access);
}

void app_conn_close(int i) { yr_desk_close(&A.desk, i); }
void app_conn_reopen(int i, bool relay) { yr_desk_reopen(&A.desk, i, relay); }
void app_conn_close_later(int i) { yr_desk_close_later(&A.desk, i); }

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
    A.pw_bad = yr_pw_weak(pw, strlen(pw));
    if (A.pw_bad) return;
    if (yr_conf_set_password(A.dir, pw, strlen(pw), NULL)) {
        yr_conf_access_load(A.dir, &A.acc, &A.pw_old);
        if (A.by_service) app_admin(ADMIN_PASSWORD);
    }
    hosting_restart();
}

void app_password_clear(void) {
    char p[1100];
    yb_snprintf(p, sizeof p, "%s/access", A.dir);
    yr_remove(p);
    yr_conf_access_load(A.dir, &A.acc, &A.pw_old);
    if (A.by_service) app_admin(ADMIN_PASSWORD);
    hosting_restart();
}

void app_owner_free_set(bool on) {
    if (A.by_service) { app_admin(on ? ADMIN_OWNER_FREE : ADMIN_OWNER_PW); return; }   /* (app_service_follow: once it is done) */
    if (!yr_conf_set_owner_free(A.dir, on)) return;
    A.acc.owner_free = on;
    hosting_restart();
}

/* restarts are allowed from here on: macOS asks once whether this program may send them ("Automation"), now that someone is
 * sitting here (it blocks until they answer: a thread of its own) */
static void power_ask(void *u) { (void)u; yr_power_allowed(true); }
void app_power_ask(void) {
    uv_thread_t t;
    if (!uv_thread_create(&t, power_ask, NULL)) uv_thread_detach(&t);
}

void app_tools_set(unsigned tools, bool fwd_lan) {
    if ((tools & ~A.acc.tools) & YR_PERM_POWER) app_power_ask();
    if (A.by_service) {   /* (an administrator's: app_service_follow shows it once the service says so) */
        uv_mutex_lock(&A.prompt_lock);
        A.W.tools_want = tools;
        A.W.lan_want = fwd_lan;
        uv_mutex_unlock(&A.prompt_lock);
        app_admin(ADMIN_TOOLS);
        return;
    }
    if (!yr_conf_set_tools(A.dir, tools, fwd_lan)) return;
    A.acc.tools = tools;
    A.acc.fwd_lan = fwd_lan;
    if (A.host) yr_host_set_access(A.host, &A.acc);   /* (from the next connection on: nobody is here, the page saw to it) */
}

static void key_make(void) {
    static const char abc[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
    uint8_t r[YR_KEY_LEN];
    yr_random(r, sizeof r);
    for (int i = 0; i < YR_KEY_LEN; i++) A.key[i] = abc[r[i] % (sizeof abc - 1)];
    A.key[YR_KEY_LEN] = 0;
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

/* the service's own account (security-review-2 V3): only a program with an administrator's rights now may change it, so
 * this one is run again as one (the system asks the person). What to log in with goes in a file of the person's own
 * (0600), its hash on the command line: a program of theirs that changes the file while the system asks is found out. */
#define LOGIN_FILE_MAX 1024
enum { SL_OK = 0, SL_FAILED = 1, SL_REFUSED = 3, SL_OFFLINE = 4, SL_CHANGED = 5 };   /* the run's exit codes */

static void sha_hex(const void *d, size_t n, char out[65]) {
    unsigned char h[32];
    yb_sha256_of(d, n, h);
    yr_hex_put(h, 32, out);
}

/* body: account_login's JSON; NULL: log out */
static void service_account(const char *body) {
    char self[1024], err[200] = "", p[1100], hash[65];
    const char *args[3];
    int n = 0, code = -1;
    bool ok = yr_self_path(self, sizeof self);
    if (body && ok) {
        static char f[LOGIN_FILE_MAX + 1];
        uint8_t r[16];
        char nonce[33];
        yr_random(r, sizeof r);   /* (so the hash, which any program here can see, says nothing of the password) */
        yr_hex_put(r, sizeof r, nonce);
        int len = yb_snprintf(f, sizeof f, "%s\n%s", nonce, body);
        ok = len > 0 && (size_t)len < sizeof f && file_put("service-login", f, true);
        sha_hex(f, strlen(f), hash);
        memset(f, 0, sizeof f);
        yb_snprintf(p, sizeof p, "%s/service-login", A.dir);
        args[n++] = "--service-login";
        args[n++] = p;
        args[n++] = hash;
    } else args[n++] = "--service-logout";
    if (ok) code = yr_run_admin(self, args, n, err, sizeof err);
    if (body) yr_remove(p);
    char say[200] = "";
    if (code < 0 && !strcmp(err, "canceled")) yb_snprintf(say, sizeof say, "%s", S(STR_svc_canceled));
    else if (code == SL_OFFLINE) yb_snprintf(say, sizeof say, "%s", S(STR_svc_offline));
    else if (code != SL_OK) yb_snprintf(say, sizeof say, "%s", S(STR_login_failed));
    uv_mutex_lock(&A.prompt_lock);
    A.W.logging_in = false;
    yb_snprintf(A.W.login_err, sizeof A.W.login_err, "%s", say);
    if (code == SL_OK && body) A.W.list_now = true;
    uv_mutex_unlock(&A.prompt_lock);
    yb_wake_ui();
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
    static char svc_body[sizeof body];
    bool svc_login = false, svc_logout = logout && nd && nd == A.svc;   /* (done below, not under the lock: the person is asked) */
    if (due && nd) {
        bool on = false;
        yr_node_number(nd, &on);
        if (on) {
            due = false;
            if (nd == A.svc) { svc_login = true; yb_snprintf(svc_body, sizeof svc_body, "%s", body); }
            else if (yr_node_request(nd, "account_login", body, true, on_login, NULL) != 0) on_login(NULL, false, NULL);
        }
    }
    if (due && yr_now_us() - body_at > LOGIN_WAIT_US) { due = false; on_login(NULL, false, NULL); }
    if (!due) memset(body, 0, sizeof body);
    if (logout && nd && !svc_logout) yr_node_request(nd, "account_logout", "{}", false, NULL, NULL);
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
    if (svc_login) { service_account(svc_body); memset(svc_body, 0, sizeof svc_body); }
    if (svc_logout) service_account(NULL);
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

#define TAKE_FILE_MAX 65536        /* a file --take-* copies: longer refused (platform.json is a few KB) */

/* the hash of a file of this folder's that --take-* is to take ("none": it is not there) */
static void take_hash(const char *name, char out[65]) {
    static char buf[TAKE_FILE_MAX + 1];   /* (the worker's only) */
    long n = file_get(name, buf, sizeof buf);
    if (n < 0) { yb_snprintf(out, 65, "none"); return; }
    sha_hex(buf, (size_t)n, out);
    memset(buf, 0, (size_t)n);
}

/* the pipe to the service opened, closed, or opened again when the service started again (a pipe that ended still says what
 * it was told at first), and its settings for the page. known: they are the service's as it is now, into *sa */
static bool svc_follow(yr_access_conf *sa) {
    bool inst = yr_svc_installed(SVC_NAME);
    uv_mutex_lock(&A.host_lock);
    if (A.svc && (!inst || yr_node_lost(A.svc))) {
        yr_node_close(A.svc);
        A.svc = NULL;
    }
    if (inst && !A.svc) {   /* (just installed, starting again, or not up yet: tried again each round) */
        static const yr_node_hooks none;
        static char upipe[1100];
        yr_conf_ui_pipe(upipe, sizeof upipe);
        char e2[200] = "";
        A.svc = yr_node_open(&(yr_node_cfg){ .pipe = upipe, .hooks = &none }, e2, sizeof e2);
    }
    bool known = A.svc && yr_node_pipe_conf(A.svc, sa) && !yr_node_lost(A.svc);   /* (told when the pipe opens and at each change) */
    uv_mutex_unlock(&A.host_lock);
    uv_mutex_lock(&A.prompt_lock);
    bool changed = A.W.svc_installed != inst || A.W.svc_acc_known != known || (known && memcmp(sa, &A.W.svc_acc, sizeof *sa));
    if (known) A.W.svc_acc = *sa;
    A.W.svc_acc_known = known;
    A.W.svc_installed = inst;
    uv_mutex_unlock(&A.prompt_lock);
    if (changed) yb_wake_ui();
    return known;
}

#define SVC_TAKES_MS 10000         /* after a run that changed the service: this long for it to be there with the new settings */

static void admin_work(void) {
    uv_mutex_lock(&A.prompt_lock);
    unsigned want = A.W.admin_want;
    int job = want & ADMIN_INSTALL ? ADMIN_INSTALL : want & ADMIN_UNINSTALL ? ADMIN_UNINSTALL
            : want & ADMIN_PASSWORD ? ADMIN_PASSWORD : want & ADMIN_PLATFORM ? ADMIN_PLATFORM
            : want & ADMIN_OWNER_FREE ? ADMIN_OWNER_FREE : want & ADMIN_OWNER_PW ? ADMIN_OWNER_PW
            : want & ADMIN_TOOLS ? ADMIN_TOOLS : want & ADMIN_RECORDS ? ADMIN_RECORDS : 0;
    A.W.admin_want &= ~(unsigned)job;
    A.W.admin_running = job;
    char tools[YR_TOOLS_TEXT];
    unsigned tools_want = A.W.tools_want;
    bool lan_want = A.W.lan_want;
    yr_tools_text(tools_want, lan_want, tools);
    for (char *q = tools; *q; q++) if (*q == ' ') *q = ',';   /* (one argument) */
    uv_mutex_unlock(&A.prompt_lock);
    if (job) {
        yb_wake_ui();
        char self[1024], err[200] = "";
        int code = -1;
        const char *args[4];
        char hash[65];
        int n = 0;
        if (job == ADMIN_INSTALL) { args[n++] = "--install-service"; args[n++] = "--user-dir"; args[n++] = A.dir; }
        if (job == ADMIN_UNINSTALL) args[n++] = "--uninstall-service";
        if (job == ADMIN_PASSWORD) { args[n++] = "--take-password"; args[n++] = A.dir; take_hash("access", hash); args[n++] = hash; }
        if (job == ADMIN_PLATFORM) { args[n++] = "--take-platform"; args[n++] = A.dir; take_hash("platform.json", hash); args[n++] = hash; }
        if (job == ADMIN_OWNER_FREE || job == ADMIN_OWNER_PW) { args[n++] = "--owner-password"; args[n++] = job == ADMIN_OWNER_PW ? "on" : "off"; }
        if (job == ADMIN_TOOLS) { args[n++] = "--remote-tools"; args[n++] = tools[0] ? tools : "none"; }
        if (job == ADMIN_RECORDS) args[n++] = "--clear-records";
        if (yr_self_path(self, sizeof self)) code = yr_run_admin(self, args, n, err, sizeof err);
        else yb_snprintf(err, sizeof err, "this program's path");
        /* (the run is over once the page has what it changed: until then its switches wait, or the next one would be
         * reckoned from the old settings and undo this) */
        for (uint64_t end = yr_now_us() + SVC_TAKES_MS * 1000u; code == 0 && job != ADMIN_UNINSTALL && job != ADMIN_RECORDS; yr_sleep_us(100000)) {
            yr_access_conf sa;
            if (svc_follow(&sa)) {
                if (job == ADMIN_TOOLS ? sa.tools == tools_want && (sa.fwd_lan == lan_want || !(tools_want & YR_PERM_FWD))
                    : job == ADMIN_OWNER_FREE || job == ADMIN_OWNER_PW ? sa.owner_free == (job == ADMIN_OWNER_FREE) : true) break;
            }
            uv_mutex_lock(&A.prompt_lock);
            bool stop = WK.stop;
            uv_mutex_unlock(&A.prompt_lock);
            if (stop) break;
            if (yr_now_us() >= end) {   /* (what else it changed is not told here: the page only waits for the pipe) */
                if (job == ADMIN_TOOLS || job == ADMIN_OWNER_FREE || job == ADMIN_OWNER_PW) { code = -1; yb_snprintf(err, sizeof err, "%s", S(STR_svc_no_answer)); }
                break;
            }
        }
        uv_mutex_lock(&A.prompt_lock);
        A.W.admin_running = 0;
        A.W.admin_last = job;
        A.W.admin_end = code == 0 ? 0 : code < 0 && !strcmp(err, "canceled") ? 1 : 2;
        if (code > 0 && !err[0]) yb_snprintf(err, sizeof err, "#%d", code);
        yb_snprintf(A.W.admin_err, sizeof A.W.admin_err, "%s", code == 0 ? "" : err);
        uv_mutex_unlock(&A.prompt_lock);
        yb_wake_ui();
    }
    yr_access_conf sa;
    svc_follow(&sa);
}

/* the viewers of this computer and its record, from the service when it hosts (the worker's; A.host under host_lock) */
static void viewers_work(void) {
    static yr_rec recs[RECS_SHOWN];
    yr_who w[YR_WHO_MAX];
    int nw = 0, nr = 0;
    uint64_t now = yr_now_us();
    uv_mutex_lock(&A.prompt_lock);
    bool want = A.W.recs_want && now - A.W.recs_want < 3000000u, clear = A.W.recs_clear;
    int nend = A.W.nend, slot[8];
    unsigned perms[8];
    for (int i = 0; i < nend; i++) { slot[i] = A.W.end[i].slot; perms[i] = A.W.end[i].perms; }
    A.W.nend = 0;
    A.W.recs_clear = false;
    uv_mutex_unlock(&A.prompt_lock);
    if (clear) yr_records_clear(A.records);
    uv_mutex_lock(&A.host_lock);
    if (A.svc) {
        char *js = NULL;
        size_t len = 0;
        for (int i = 0; i < nend; i++) yr_node_pipe_host(A.svc, perms[i] ? YR_NP_HOST_TAKE : YR_NP_HOST_DROP, (uint32_t)slot[i], perms[i], NULL, NULL);
        if (yr_node_pipe_host(A.svc, YR_NP_HOST_WHO, 0, 0, &js, &len) == 0) nw = yr_who_parse(js, len, (int64_t)time(NULL), w, YR_WHO_MAX);
        free(js);
        js = NULL;
        if (want && yr_node_pipe_host(A.svc, YR_NP_HOST_RECORDS, 0, RECS_SHOWN, &js, &len) == 0)
            for (char *s = js; s && *s && nr < RECS_SHOWN;) {
                char *e = strchr(s, '\n');
                size_t k = e ? (size_t)(e - s) : strlen(s);
                if (yr_rec_parse(s, k, &recs[nr])) nr++;
                s = e ? e + 1 : NULL;
            }
        free(js);
    } else if (A.host) {
        for (int i = 0; i < nend; i++) { if (perms[i]) yr_host_revoke(A.host, slot[i], perms[i]); else yr_host_drop(A.host, slot[i]); }
        nw = yr_host_viewers(A.host, w, YR_WHO_MAX);
    }
    bool svc = A.svc != NULL;
    uv_mutex_unlock(&A.host_lock);
    if (want && !svc) nr = yr_records_read(A.records, 0, RECS_SHOWN, recs);
    if (nw < 0) nw = 0;
    uv_mutex_lock(&A.prompt_lock);
    bool changed = nw != A.W.nwho || (want && (nr != A.W.nrecs || (nr && memcmp(&recs[0], &A.W.recs[0], sizeof recs[0]))));
    for (int i = 0; i < nw; i++) changed |= w[i].slot != A.W.who[i].slot || w[i].grant != A.W.who[i].grant;
    memcpy(A.W.who, w, (size_t)nw * sizeof w[0]);
    A.W.nwho = nw;
    if (svc) A.viewers = nw;
    if (want) { memcpy(A.W.recs, recs, (size_t)nr * sizeof recs[0]); A.W.nrecs = nr; }
    uv_mutex_unlock(&A.prompt_lock);
    if (changed) yb_wake_ui();
}

void app_viewer_end(int slot, unsigned perms) {
    uv_mutex_lock(&A.prompt_lock);
    if (A.W.nend < (int)(sizeof A.W.end / sizeof A.W.end[0])) { A.W.end[A.W.nend].slot = slot; A.W.end[A.W.nend++].perms = perms; }
    work_poke();
    uv_mutex_unlock(&A.prompt_lock);
}

void app_records_clear(void) {
    if (A.by_service) { app_admin(ADMIN_RECORDS); return; }
    uv_mutex_lock(&A.prompt_lock);
    A.W.recs_clear = true;
    work_poke();
    uv_mutex_unlock(&A.prompt_lock);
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
    if (inst && A.W.svc_acc_known) { A.acc.owner_free = A.W.svc_acc.owner_free; A.acc.tools = A.W.svc_acc.tools; A.acc.fwd_lan = A.W.svc_acc.fwd_lan; }
    A.svc_ready = !inst || (A.W.svc_acc_known && !A.W.admin_running && !A.W.admin_want);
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
        viewers_work();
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
                char fresh[YR_CODE_LEN + 1];
                yr_code_make(fresh);
                if (getenv("YREMOTE_CODE") && strlen(getenv("YREMOTE_CODE")) == YR_CODE_LEN) memcpy(fresh, getenv("YREMOTE_CODE"), YR_CODE_LEN);   /* (tests) */
                yr_node_pairing_set(nd, fresh);
            } else if (nd != A.svc && !getenv("YREMOTE_CODE")) yr_node_code_tick(nd);   /* (the service keeps its own fresh) */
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
        if (!WK.stop && !A.W.fetch && !A.W.renew && !A.W.login && !A.W.logout && !A.W.list_now && !A.W.page_next[0] && !A.W.link && !A.W.admin_want && !A.W.nend && !A.W.recs_clear) uv_cond_timedwait(&WK.cv, &A.prompt_lock, (uint64_t)WORK_EVERY_MS * 1000000u);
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

/* (the UI thread) a connection went live with "remember": its password kept by the system for its target */
void app_saved_note(int slot) {
    conn_x *x = &A.cx[slot];
    if (!x->save_pw[0]) return;
    app_secret_put(app_pw_name(A.desk.conns[slot].target), x->save_pw);
    memset(x->save_pw, 0, sizeof x->save_pw);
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
    o.temp_code = true;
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

/* <from>/<name> copied over <to>/<name> (written aside, then renamed); not in from: removed from to. hash: what the
 * window saw there ("none": nothing), so nothing else put there meanwhile is taken. false on failure */
static bool copy_one(const char *from, const char *to, const char *name, const char *hash) {
    char src[1200], dst[1200], tmp[1210];
    yb_snprintf(src, sizeof src, "%s/%s", from, name);
    yb_snprintf(dst, sizeof dst, "%s/%s", to, name);
    yb_snprintf(tmp, sizeof tmp, "%s.tmp", dst);
    FILE *f = yr_fopen(src, "rb");
    if (!f) { if (strcmp(hash, "none")) return false; yr_remove(dst); return !yr_exists(dst); }
    static char buf[TAKE_FILE_MAX + 1];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    char h[65];
    sha_hex(buf, n, h);
    if (n > TAKE_FILE_MAX || strcmp(h, hash)) { memset(buf, 0, n); return false; }
    FILE *o = yr_fopen(tmp, "wb");
    bool ok = o && fwrite(buf, 1, n, o) == n;
    if (o) ok = fclose(o) == 0 && ok;
    memset(buf, 0, n);
    if (ok) yr_chmod_private(tmp);
    if (!ok || yr_rename(tmp, dst) != 0) { yr_remove(tmp); return false; }
    return true;
}

/* --service-login <file> <its sha256>, --service-logout: as an administrator, the service's node asked over its pipe */
#define SL_WAIT_US 20000000u        /* for the service to be online, and then for the platform's answer */
static struct { uv_mutex_t lock; int done; } SLOG;   /* done: 0 not yet, 1 fine, 2 refused */
static void slog_reply(void *u, bool ok, const char *reply) {
    (void)u;
    char err[200] = "";
    if (!ok && reply && yr_reply_error(reply, strlen(reply), err, sizeof err)) fprintf(stderr, "yremote: %s\n", err);
    uv_mutex_lock(&SLOG.lock);
    SLOG.done = ok ? 1 : 2;
    uv_mutex_unlock(&SLOG.lock);
}

/* who may come in was changed in the service's folder: read again by it, its number, code and windows as they were. Only one
 * that does not (stopped, or an older one) is started again */
#define REREAD_MS 3000
static void service_reread(const char *dir) {
    char err[200] = "";
    if (yr_conf_reread(dir, REREAD_MS)) return;
    if (!yr_svc_restart(SVC_NAME, err, sizeof err)) fprintf(stderr, "yremote: restart the service: %s\n", err);
}

static int service_login(const char *file, const char *hash) {
    static char f[LOGIN_FILE_MAX + 1];
    const char *body = "{}";
    if (file) {
        FILE *in = yr_fopen(file, "rb");
        size_t n = in ? fread(f, 1, sizeof f - 1, in) : 0;
        if (in) fclose(in);
        f[n] = 0;
        char h[65];
        sha_hex(f, n, h);
        const char *nl = strchr(f, '\n');
        if (!nl || strcmp(h, hash)) { fprintf(stderr, "yremote: the login's file is not the one that was written\n"); return SL_CHANGED; }
        body = nl + 1;
    }
    static const yr_node_hooks none;
    char upipe[1100], err[200] = "";
    yr_conf_ui_pipe(upipe, sizeof upipe);
    yr_node *n = yr_node_open(&(yr_node_cfg){ .pipe = upipe, .hooks = &none }, err, sizeof err);
    int rc = SL_OFFLINE, done = 0;
    bool on = false;
    if (n) {
        for (uint64_t t0 = yr_now_us(); !on && yr_now_us() - t0 < SL_WAIT_US;) { yr_node_number(n, &on); if (!on) yr_sleep_us(100000); }
    } else fprintf(stderr, "yremote: the service is not reachable: %s\n", err);
    if (on) {
        uv_mutex_init(&SLOG.lock);
        rc = SL_FAILED;
        if (yr_node_request(n, file ? "account_login" : "account_logout", body, file != NULL, slog_reply, NULL) == 0)
            for (uint64_t t0 = yr_now_us(); !done && yr_now_us() - t0 < SL_WAIT_US;) {
                yr_sleep_us(50000);
                uv_mutex_lock(&SLOG.lock);
                done = SLOG.done;
                uv_mutex_unlock(&SLOG.lock);
            }
        rc = done == 1 ? SL_OK : done == 2 ? SL_REFUSED : SL_FAILED;
    }
    memset(f, 0, sizeof f);
    if (n) yr_node_close(n);
    return rc;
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
    if (!strcmp(cmd, "--user-host")) return yr_user_host_main(argc, argv);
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
        char user[1100], self[1024], prog[1100];
        bool again = yr_svc_installed(SVC_NAME);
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
        /* (the service runs as SYSTEM / root: from where only an administrator can change it; the session process on macOS
         * is this .app, whose Screen Recording permission the person gave) */
        if (!yr_self_path(self, sizeof self) || !yr_prog_install(self, prog, sizeof prog, err, sizeof err) ||
            !yr_svc_install(SVC_NAME, "YRemote", prog, self, err, sizeof err)) {
            fprintf(stderr, "yremote: cannot install the service: %s\n", err);
            return 1;
        }
        /* (decisions A5: without the allow rule, a "public" network's blocking rule keeps everyone out) */
        if (!yr_firewall_allow("YRemote", prog, err, sizeof err)) fprintf(stderr, "yremote: the firewall rule: %s\n", err);
#ifdef _WIN32
        if (again && !yr_svc_restart(SVC_NAME, err, sizeof err)) fprintf(stderr, "yremote: restart the service: %s\n", err);   /* (the new program) */
#else
        (void)again;
#endif
        printf("yremote: the service is installed (%s), it runs %s\n", dir, prog);
        return 0;
    }
    if (!strcmp(cmd, "--status") || !strcmp(cmd, "--new-code")) {   /* (the service's number and code: a computer with no window) */
        static const yr_node_hooks none;
        char upipe[1100], e2[200] = "";
        yr_conf_ui_pipe(upipe, sizeof upipe);
        yr_node *n = yr_node_open(&(yr_node_cfg){ .pipe = upipe, .hooks = &none }, e2, sizeof e2);
        if (!n) { fprintf(stderr, "yremote: the service is not reachable: %s\n", e2); return 1; }
        if (!strcmp(cmd, "--new-code")) {
            char fresh[YR_CODE_LEN + 1];
            yr_code_make(fresh);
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
    if (!strcmp(cmd, "--clear-records")) {   /* (the service's record of who connected: an administrator) */
        static const yr_node_hooks none;
        char upipe[1100], e2[200] = "";
        yr_conf_ui_pipe(upipe, sizeof upipe);
        yr_node *n = yr_node_open(&(yr_node_cfg){ .pipe = upipe, .hooks = &none }, e2, sizeof e2);
        int rc = n ? yr_node_pipe_host(n, YR_NP_HOST_CLEAR, 0, 0, NULL, NULL) : -1;
        if (rc) fprintf(stderr, "yremote: the record was not cleared: %s\n", n ? "not with an administrator's rights, or an older service" : e2);
        if (n) yr_node_close(n);
        return rc ? 1 : 0;
    }
    if (!strcmp(cmd, "--set-password") && argc > 2) {   /* (the access password: the service's, an administrator; else this user's) */
        const char *pw = argv[2];
        int weak = yr_pw_weak(pw, strlen(pw));
        if (weak == YR_PW_SHORT) { fprintf(stderr, "yremote: at least %d characters\n", YR_PW_MIN); return 1; }
        if (weak) { fprintf(stderr, "yremote: that password is among the first anyone tries: another one\n"); return 1; }
        bool svc = yr_svc_installed(SVC_NAME);
        char udir[1100];
        const char *home = getenv("HOME") ? getenv("HOME") : getenv("USERPROFILE");
        yb_snprintf(udir, sizeof udir, "%s/.yremote", home ? home : ".");
        const char *to = svc ? dir : udir;
        if (!svc) yr_mkdir(udir);
        yr_conf pc;
        memset(&pc, 0, sizeof pc);
        if (!yr_conf_set_password(to, pw, strlen(pw), &pc)) { fprintf(stderr, "yremote: cannot write %s (an administrator?)\n", to); return 1; }
        if (svc) service_reread(dir);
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
    if (!strcmp(cmd, "--service-login") && argc > 3) return service_login(argv[2], argv[3]);
    if (!strcmp(cmd, "--service-logout")) return service_login(NULL, NULL);
    if (!strcmp(cmd, "--owner-password") && argc > 2) {   /* on: my account's devices give the access password too; off: they need none */
        bool on = !strcmp(argv[2], "on");
        if (!on && strcmp(argv[2], "off")) { fprintf(stderr, "yremote: --owner-password on|off\n"); return 1; }
        if (!yr_svc_installed(SVC_NAME)) { fprintf(stderr, "yremote: no service\n"); return 1; }
        if (!yr_conf_set_owner_free(dir, !on)) { fprintf(stderr, "yremote: cannot write %s (an administrator?)\n", dir); return 1; }
        service_reread(dir);
        return 0;
    }
    if (!strcmp(cmd, "--remote-tools") && argc > 2) {   /* what a viewer with the access password (or my account's) may use: fs,term,fwd|fwd-lan,privacy,power or none */
        unsigned tools = 0;
        bool lan = false;
        if (strcmp(argv[2], "none") && !yr_tools_parse(argv[2], &tools, &lan)) { fprintf(stderr, "yremote: --remote-tools none | fs,term,fwd,fwd-lan,privacy,power\n"); return 1; }
        if (!yr_svc_installed(SVC_NAME)) { fprintf(stderr, "yremote: no service\n"); return 1; }
        if (!yr_conf_set_tools(dir, tools, lan)) { fprintf(stderr, "yremote: cannot write %s (an administrator?)\n", dir); return 1; }
        service_reread(dir);
        return 0;
    }
    if ((!strcmp(cmd, "--take-password") || !strcmp(cmd, "--take-platform")) && argc > 3) {
        /* (the window's buttons, as an administrator: the person's access password (its salt and key, never the password)
         * or platform set in their own folder argv[2], made the service's too; none there: the service's removed) */
        if (!yr_svc_installed(SVC_NAME)) { fprintf(stderr, "yremote: no service\n"); return 1; }
        const char *name = !strcmp(cmd, "--take-password") ? "access" : "platform.json";
        if (!copy_one(argv[2], dir, name, argv[3])) { fprintf(stderr, "yremote: cannot write %s/%s (an administrator?)\n", dir, name); return 1; }
        if (!strcmp(name, "access")) service_reread(dir);   /* (the platform is its libnpf's: started again with it) */
        else if (!yr_svc_restart(SVC_NAME, err, sizeof err)) fprintf(stderr, "yremote: restart the service: %s\n", err);
        printf("yremote: the service's %s is the same as %s's\n", name, argv[2]);
        return 0;
    }
    if (!strcmp(cmd, "--uninstall-service")) {
        if (!yr_svc_uninstall(SVC_NAME, err, sizeof err)) { fprintf(stderr, "yremote: %s\n", err); return 1; }
        char self[1024];
        if (yr_self_path(self, sizeof self)) yr_firewall_remove("YRemote", self);
        char prog[1100];
        if (yr_prog_copy_path(self, prog, sizeof prog)) yr_firewall_remove("YRemote", prog);
        yr_prog_uninstall();
        printf("yremote: the service is removed (its folder %s is kept)\n", dir);
        return 0;
    }
    return -1;
}

#ifdef _WIN32
/* a windowed program: a command typed in a console (--status, --install-service) prints into that console; one run with
 * its output already given somewhere (the installer's nsExec, a pipe) keeps it there. The window and the service: none */
static void console_for_commands(int argc, char **argv) {
    if (argc < 2 || !strcmp(argv[1], "--service") || !strcmp(argv[1], "--agent") || !strcmp(argv[1], "--user-host")) return;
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
    if (A.desk.front < 0 || !A.desk.conns[A.desk.front].used) return;
    yr_remote_view *rv = &A.desk.conns[A.desk.front].view;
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

/* (tests: YREMOTE_TEST_INPUT="SECONDS WHAT ..;..": a person's hand, in order: "3 m 200 300" the pointer there, "d" / "u"
 * the left button, "D" / "U" the right one, "k CODE MODS" a key (cui_key, CUI_MOD_*), "t TEXT" typed, "K CODE DOWN MODS" a
 * key as the system says it (its own code) to the picture, "f 0" another window in front, "f 1" this one again) */
static void test_input(cui_ctx *ui) {
    static const char *at;
    static double t0;
    static bool begun, behind;
    if (!begun) {
        begun = true;
        at = getenv("YREMOTE_TEST_INPUT");
        t0 = cui_time(ui);
#ifdef __APPLE__
        if (at)   /* (the person's own mouse goes through the window: it neither disturbs the test nor is caught by it) */
            ((void (*)(id, SEL, BOOL))objc_msgSend)((id)cui_app_native_window(A.app), sel_registerName("setIgnoresMouseEvents:"), YES);
#endif
    }
    if (!at || !*at) return;
    cui_request_wakeup(ui, 0.016f);
    cui_input_focus(ui, !behind);   /* (a test's window is not the front one: as if it were) */
    char *e, what;
    double t = strtod(at, &e);
    if (cui_time(ui) - t0 < t) return;   /* (one a frame: a press and its release are never the same one) */
    while (*e == ' ') e++;
    what = *e ? *e++ : 0;
    const char *end = strchr(e, ';');
    size_t n = end ? (size_t)(end - e) : strlen(e);
    if (what == 'm') { float x = strtof(e, &e), y = strtof(e, NULL); cui_input_mouse_move(ui, x, y); }
    else if (what == 'd' || what == 'u') cui_input_mouse_button(ui, CUI_MOUSE_LEFT, what == 'd');
    else if (what == 'D' || what == 'U') cui_input_mouse_button(ui, CUI_MOUSE_RIGHT, what == 'D');
    else if (what == 'k') { int k = (int)strtol(e, &e, 10), m = (int)strtol(e, NULL, 10); cui_input_key(ui, (cui_key)k, true, m); cui_input_key(ui, (cui_key)k, false, m); }
    else if (what == 'K') { int c = (int)strtol(e, &e, 10), down = (int)strtol(e, &e, 10), m = (int)strtol(e, NULL, 10); yr_desk_key(&A.desk, c, down != 0, m); }
    else if (what == 'f') behind = strtol(e, NULL, 10) == 0;
    else if (what == 't' && n > 1) {
        char text[200];
        yb_snprintf(text, sizeof text, "%.*s", (int)(n - 1 < 199 ? n - 1 : 199), e + 1);
        cui_input_text(ui, text);
    }
    at = end ? end + 1 : NULL;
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
    uv_cond_init(&A.prompt_cv);
    A.sidebar = true;
    app_desk_init();   /* (the sessions: libyremote's yr_desk; before the demo opens its made-up ones) */
    if (getenv("YREMOTE_DEMO")) app_demo_init();   /* (a look at the design: made-up devices and sessions) */
    app_secrets_init(A.dir, A.demo);               /* (a demo's in memory: nothing reaches the Keychain) */
    if (!A.demo) {   /* (the passwords an older version kept in a file) */
        char old[1100];
        yb_snprintf(old, sizeof old, "%s/saved.json", A.dir);
        app_secrets_take_saved(old);
    }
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
    yr_desk_install(cui_app_ui(app));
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
    A.desk.host.app = app;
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
    if (getenv("YREMOTE_PAGE") && !strcmp(getenv("YREMOTE_PAGE"), "conn") && A.desk.front >= 0) A.page = PAGE_CONN;
    if (getenv("YREMOTE_PAGE") && !strcmp(getenv("YREMOTE_PAGE"), "new")) A.page = PAGE_NEW;   /* (tests: the page shown first) */
    if (getenv("YREMOTE_NO_SIDEBAR")) A.sidebar = false;
    if (getenv("YREMOTE_TEST_CORNER")) A.desk.stats_corner = true;   /* (tests: the details in the picture's corner) */   /* (tests: the sidebar folded away) */   /* (tests and demos: take connections from the start) */
    if (getenv("YREMOTE_CONNECT")) {                 /* (tests: "address:port key [access password]") */
        yb_snprintf(A.target, sizeof A.target, "%s", getenv("YREMOTE_CONNECT"));
        char *sp = strchr(A.target, ' ');
        if (sp) {
            *sp = 0;
            yb_snprintf(A.secret, sizeof A.secret, "%s", sp + 1);
            char *sp2 = strchr(A.secret, ' ');
            if (sp2) { *sp2 = 0; yb_snprintf(A.access, sizeof A.access, "%s", sp2 + 1); }
        }
        if (getenv("YREMOTE_TEST_OPEN_TAB")) {   /* (tests: that tab first, no picture) */
            A.open_tab = (unsigned)atoi(getenv("YREMOTE_TEST_OPEN_TAB"));
            yb_snprintf(A.open_tab_for, sizeof A.open_tab_for, "%s", A.target);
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
            conn_ui *c = &A.desk.conns[i];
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
        bool video = A.desk.front >= 0 && A.desk.conns[A.desk.front].used && A.desk.conns[A.desk.front].state == YR_VS_LIVE;
        cui_app_set_low_latency(app, video && !getenv("YREMOTE_VSYNC"));   /* (a video in front: frames out as soon as drawn; YREMOTE_VSYNC: the A/B) */
        bool busy = A.host != NULL;
        for (int i = 0; i < CONNS_MAX; i++) busy |= A.desk.conns[i].used;
        yr_keep_awake(busy);   /* (no App Nap while connected or hosting: the other side would drop us) */
        cui_vec2 sz = cui_app_size(app);
        static int test_step;   /* (tests: YREMOTE_TEST_CLICK: a move and a click in the middle of the picture once live) */
        if (getenv("YREMOTE_TEST_CLICK") && video && test_step < 200 && A.desk.conns[A.desk.front].view.last_rect.w > 0) {
            test_step++;
            cui_rect pr = A.desk.conns[A.desk.front].view.last_rect;
            float cx = pr.x + pr.w / 2, cy = pr.y + pr.h / 2;
            if (test_step == 60) cui_input_mouse_move(ui, cx, cy);
            if (test_step == 70) cui_input_mouse_move(ui, cx + 40, cy + 20);
            if (test_step == 80) cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
            if (test_step == 84) cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
        }
        static int scroll_step;   /* (tests: YREMOTE_TEST_SCROLL=n: the page scrolled down n notches, for a screenshot of what is below) */
        if (getenv("YREMOTE_TEST_SCROLL") && ++scroll_step > 20 && scroll_step <= 20 + atoi(getenv("YREMOTE_TEST_SCROLL"))) {
            cui_input_mouse_move(ui, win_w * 0.6f, win_h * 0.5f);
            cui_input_scroll(ui, 0, -1.0f);
        }
        if (getenv("YREMOTE_TEST_SCROLL")) cui_request_wakeup(ui, 0.016f);
        kit_tr_cui_strings(ui);   /* (CUI's own words, the file browser's, in the interface's language) */
        test_input(ui);
        static int wheel_step;   /* (tests: YREMOTE_TEST_WHEEL: the pointer in the middle, a notch every 30 frames, 2 down 2 up) */
        if (getenv("YREMOTE_TEST_WHEEL") && video && A.desk.conns[A.desk.front].view.last_rect.w > 0) {
            cui_rect pr = A.desk.conns[A.desk.front].view.last_rect;
            if (wheel_step == 0) cui_input_mouse_move(ui, pr.x + pr.w / 2, pr.y + pr.h / 2);
            if (++wheel_step % 30 == 0 && wheel_step > 60) cui_input_scroll(ui, 0, (wheel_step / 60) % 2 ? 1.0f : -1.0f);
            cui_request_wakeup(ui, 0.016f);
        }
        app_service_follow();
        if (A.demo) app_demo_frame();
        {   /* a viewer's prompt just opened: the window in front (also from the tray or the Dock), the system's eye on it */
            static bool asked;
            uv_mutex_lock(&A.prompt_lock);
            bool open = A.prompt_open && !A.prompt_done;
            uv_mutex_unlock(&A.prompt_lock);
            if (open && !asked) { cui_app_activate(app); yr_attention(); }
            asked = open;
        }
        app_window(ui, sz.x, sz.y);
        yr_desk_frame(ui, &A.desk);   /* (sessions closed after the frame that drew them; the clipboard both ways; the keys' grab) */
        uint64_t now = yr_now_us();
        static uint64_t last_cursor;
        static bool host_sent;   /* (tests: a file to the viewer watching here once it is there) */
        if (!host_sent && getenv("YREMOTE_HOST_SEND_FILE") && A.host && A.viewers > 0)
            host_sent = yr_host_send_file(A.host, getenv("YREMOTE_HOST_SEND_FILE")) != 0;
        static bool test_sent;   /* (tests: a file to the computer in front once it is live) */
        if (!test_sent && getenv("YREMOTE_SEND_FILE") && A.desk.front >= 0 && A.desk.conns[A.desk.front].used && A.desk.conns[A.desk.front].state == YR_VS_LIVE)
            test_sent = yr_viewer_send_file(A.desk.conns[A.desk.front].v, getenv("YREMOTE_SEND_FILE")) != 0;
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
    yr_desk_free(&A.desk);
    if (WK.started) {   /* (the worker ends within a second; an HTTP fetch at most its timeout) */
        uv_mutex_lock(&A.prompt_lock);
        WK.stop = true;
        uv_cond_signal(&WK.cv);
        uv_mutex_unlock(&A.prompt_lock);
        uv_thread_join(&WK.t);
    }
    app_hosting_set(false);
    yr_records_close(A.records);
    if (A.svc) yr_node_close(A.svc);
    app_tray_close();
    cui_app_destroy(app);
    return 0;
}
