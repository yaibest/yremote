/* The window (docs/design/app.md, research/yremote-界面设计.html): ykit's parts on its theme, ycode's family.
 *
 *   the frame         two cards on the frame's color: the sidebar (it folds away, ⌘⇧S) and the content page
 *   the sidebar       this computer's card (taking connections, its address and key, who is connected), a new
 *                     connection, the computers connected now (their path and delay), the recent ones
 *   the pages         connect (a form, the recent ones as tiles), the computer in front (a toolbar over its
 *                     picture: path, delay, view or control, clipboard, a file, fit, disconnect), this computer
 *                     (taking connections, unattended, macOS permissions)
 *   the prompt        a viewer asking: what it may do, as boxes (see, control, sound first: decisions A3), a countdown
 *
 * Views use ykit; CUI directly only for layout and canvases (ykit's rule). Words: S(STR_*). */
#include <ykit/kit.h>   /* (before app.h: see `small` below) */
#include "app/app.h"
#include "yremote/base/yrutil.h"
#include "yremote/base/keys.h"
#include "yremote/os/capture.h"
#include "yremote/os/inject.h"
#include "yremote/os/spawn.h"
#include "yremote/os/svc.h"
#include "yremote/os/time.h"
#include "yremote/proto/caps.h"
#include "yremote/proto/policy.h"
#include "yremote/service/conf.h"
#include "app/strings.h"

#include <ykit/kit.h>
#include <ykit/askcard.h>
#include <ykit/look.h>
#include <ykit/metrics.h>
#include <ykit/split.h>
#include <ykit/tabs.h>

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>

/* (Windows: rpcndr.h, through uv.h and windows.h, makes `small` a macro; ykit's kit_text_opts has a field of that
 * name. The kit's headers come first here (their own include of kit.h sees no macro when uv.h came later)) */
#ifdef small
#undef small
#endif

#define SIDE_W 264.0f         /* the sidebar's card */
#define FORM_W 440.0f         /* the connect form */
#define PAGE_W 660.0f         /* this computer's page */
#define BAR_H KIT_TOP_BAR      /* the toolbar over a picture (the cards' first row) */
#define ROW_H 44.0f           /* a computer's row: its name and a line under it */
#define TILE_H 66.0f
#define HINT_S 3.0            /* the keyboard hint shows this long after the picture takes the keys */
#define FILE_CARD_S 4.0       /* a file's card stays this long after it ended */
#define STAGE_BG 0x101216ffu  /* behind a picture: dark in both themes (a screen is shown on it) */

/* ---- small painted parts ---- */

static cui_color tone(int t) {   /* a state's dot: 0 none, 1 good, 2 a warning, 3 off */
    const kit_palette *p = kit_pal();
    return t == 1 ? kit_c(p->git[KIT_GIT_ADDED]) : t == 2 ? kit_c(p->warning) : t == 3 ? kit_c(p->text_dim) : CUI_RGBA(0);
}

typedef struct { int tone; } dot_paint;
static void paint_dot(cui_ctx *ui, cui_rect r, void *u) {
    const dot_paint *d = u;
    float cx = r.x + r.w / 2, cy = r.y + r.h / 2, s = 7;
    cui_color c = tone(d->tone);
    if (d->tone == 1 || d->tone == 2) {   /* (a halo: on, or a problem) */
        cui_color h = c;
        h.a = 48;
        cui_draw_rect(ui, (cui_rect){ cx - s / 2 - 3, cy - s / 2 - 3, s + 6, s + 6 }, CUI_CORNERS((s + 6) / 2), h);
    }
    cui_draw_rect(ui, (cui_rect){ cx - s / 2, cy - s / 2, s, s }, CUI_CORNERS(s / 2), c);
}
/* a number in threes ("730 283 994"): read out to the other side */
static void number_text(uint64_t n, char *out, size_t cap) {
    char d[24];
    yb_snprintf(d, sizeof d, "%llu", (unsigned long long)n);
    size_t len = strlen(d), o = 0;
    for (size_t i = 0; i < len && o + 2 < cap; i++) {
        if (i && (len - i) % 3 == 0) out[o++] = ' ';
        out[o++] = d[i];
    }
    out[o] = 0;
}

static void dot(cui_ctx *ui, const char *id, int t) {
    dot_paint d = { t };
    cui_canvas(ui, id, CUI_PX(14), CUI_PX(14), paint_dot, &d, sizeof d);
}

/* a CUI icon in the muted color, 16 in a 20 square */
typedef struct { const char *icon; } icon_paint;
static void paint_icon(cui_ctx *ui, cui_rect r, void *u) {
    cui_draw_icon(ui, ((const icon_paint *)u)->icon, r, 16, kit_c(kit_pal()->text_muted));
}
static void icon(cui_ctx *ui, const char *id, const char *name) {
    icon_paint ip = { name };
    cui_canvas(ui, id, CUI_PX(20), CUI_PX(20), paint_icon, &ip, sizeof ip);
}

/* the key in groups of four, large, in the code font (read out to the other side) */
typedef struct { char text[40]; float size; } key_paint;
static void paint_key(cui_ctx *ui, cui_rect r, void *u) {
    const key_paint *k = u;
    cui_draw_text(ui, CUI_FONT_MONO, k->size, (cui_vec2){ r.x, kit_text_top(ui, CUI_FONT_MONO, k->size, r.y, r.h) },
                  kit_c(kit_pal()->text), k->text, -1);
}
static void key_text(cui_ctx *ui, const char *id, const char *key, float size) {
    key_paint k;
    memset(&k, 0, sizeof k);
    k.size = size;
    size_t o = 0;
    bool group = !strchr(key, ' ');
    for (size_t i = 0; key[i] && o + 2 < sizeof k.text; i++) {
        if (group && i && i % 4 == 0) k.text[o++] = ' ';
        k.text[o++] = key[i];
    }
    float w = cui_measure_text(ui, CUI_FONT_MONO, size, k.text, -1).width + 2;
    cui_canvas(ui, id, CUI_PX(w), CUI_PX(size + 8), paint_key, &k, sizeof k);
}

/* a computer's row in the sidebar: an icon, the name, a line under it (a dot before it), a note at the right */
typedef struct {
    char name[128], sub[160], note[32];
    const char *icon;
    int tone;
    bool selected, hovered;
    bool closable;                /* an x at the right while hovered (a session's: disconnects only it) */
} row_paint;

static cui_rect row_close_rect(cui_rect r) { return (cui_rect){ r.x + r.w - 30, r.y + (r.h - 22) / 2, 22, 22 }; }
static bool in_rect(cui_vec2 m, cui_rect r) { return m.x >= r.x && m.y >= r.y && m.x < r.x + r.w && m.y < r.y + r.h; }

static void paint_row(cui_ctx *ui, cui_rect r, void *u) {
    const row_paint *w = u;
    const kit_palette *p = kit_pal();
    kit_item_band(ui, r, w->selected, true, w->hovered);
    float x = r.x + 10;
    cui_draw_icon(ui, w->icon, (cui_rect){ x, r.y, 18, r.h }, 16, kit_c(w->selected ? p->accent : p->text_muted));
    x += 28;
    float right = r.x + r.w - 10;
    if (w->closable && w->hovered) {
        cui_rect cr = row_close_rect(r);
        if (in_rect(cui_mouse_pos(ui), cr)) cui_draw_rect(ui, cr, CUI_CORNERS(5), kit_c(p->hover));
        cui_draw_icon(ui, CUI_ICON_X, cr, 13, kit_c(p->text_muted));
        right = cr.x - 4;
    } else if (w->note[0]) {
        float nw = cui_measure_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, w->note, -1).width;
        cui_draw_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, (cui_vec2){ right - nw, kit_text_top(ui, CUI_FONT_BODY, KIT_FONT_SMALL, r.y, r.h) },
                      kit_c(p->text_dim), w->note, -1);
        right -= nw + 8;
    }
    char fit[160];
    kit_fit_text(ui, CUI_FONT_MEDIUM, KIT_FONT, w->name, right - x, false, fit, sizeof fit);
    cui_draw_text(ui, CUI_FONT_MEDIUM, KIT_FONT, (cui_vec2){ x, kit_text_top(ui, CUI_FONT_MEDIUM, KIT_FONT, r.y + 3, 20) }, kit_c(p->text), fit, -1);
    float sx = x;
    if (w->tone) {
        float cy = r.y + 31;
        cui_draw_rect(ui, (cui_rect){ sx, cy - 3, 6, 6 }, CUI_CORNERS(3), tone(w->tone));
        sx += 11;
    }
    kit_fit_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, w->sub, right - sx, false, fit, sizeof fit);
    cui_draw_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, (cui_vec2){ sx, kit_text_top(ui, CUI_FONT_BODY, KIT_FONT_SMALL, r.y + 21, 20) },
                  kit_c(p->text_muted), fit, -1);
}

static const char *path_text(int p) {
    return p == YR_PATH_P2P ? S(STR_path_p2p) : p == YR_PATH_UDP_RELAY ? S(STR_path_relay) : p == YR_PATH_WS_RELAY ? S(STR_path_ws)
         : S(STR_path_none);
}

/* the path in full (the details' card and the picture's corner): which relay, UDP or WebSocket over TCP */
static const char *path_text_long(int p) {
    return p == YR_PATH_UDP_RELAY ? S(STR_path_relay_long) : p == YR_PATH_WS_RELAY ? S(STR_path_ws_long) : path_text(p);
}

static const char *state_text(const conn_ui *c) {
    switch (c->state) {
    case YR_VS_CONNECTING: return c->was_live ? S(STR_reconnecting) : S(STR_connecting);
    case YR_VS_ASKING: return S(STR_asking);
    case YR_VS_REFUSED: return S(STR_refused);
    case YR_VS_CLOSED: return S(STR_closed);
    default: return "";
    }
}

/* a refusal's reason as the host gave it ({"why": ...}), in words; libnpf's own text as it is */
static const char *why_text(const char *why) {
    static const struct { const char *k; str_id s; } m[] = { { "screen", STR_why_screen }, { "password", STR_why_password },
        { "codec", STR_why_codec }, { "encoder", STR_why_encoder }, { "hello", STR_why_hello } };
    if (!strcmp(why, "refused")) return "";   /* (the state says so already) */
    if (!strncmp(why, "capture: ", 9)) {   /* (allowed, but the capture failed: the system's words) */
        static char t[300];
        SF(t, sizeof t, STR_why_capture, KIT_TS("why", why + 9));
        return t;
    }
    for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) if (!strcmp(why, m[i].k)) return S(m[i].s);
    return why;
}

/* when, as a person says it: the time today, "Yesterday", else the day */
static void when_text(int64_t t, char *out, size_t cap) {
    out[0] = 0;
    if (t <= 0) return;
    time_t tt = (time_t)t, now = time(NULL);
    struct tm a, b;
#ifdef _WIN32
    localtime_s(&a, &tt);
    localtime_s(&b, &now);
#else
    localtime_r(&tt, &a);
    localtime_r(&now, &b);
#endif
    if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday) yb_snprintf(out, cap, "%02d:%02d", a.tm_hour, a.tm_min);
    else if ((a.tm_year == b.tm_year && a.tm_yday + 1 == b.tm_yday)) yb_snprintf(out, cap, "%s", S(STR_yesterday));
    else yb_snprintf(out, cap, "%02d-%02d", a.tm_mon + 1, a.tm_mday);
}


/* ---- the sidebar ---- */

static void me_card(cui_ctx *ui) {
    const kit_palette *p = kit_pal();
    cui_column(ui, .width = CUI_FILL, .pad = 10, .gap = 2, .radius = 9, .bg = kit_c(p->group_bg), .border = 1, .border_color = kit_c(p->border)) {
        char title[200];
        SF(title, sizeof title, STR_me_title, KIT_TS("name", A.name));
        cui_row(ui, .width = CUI_FILL, .gap = 6, .align = CUI_ALIGN_CENTER) {
            int dt = A.by_service || A.hosting ? 1 : A.host_err[0] ? 2 : 3;
            uv_mutex_lock(&A.prompt_lock);
            if (dt == 1 && A.plat_has_cred && !A.W.online) dt = 2;   /* (on a platform and not reaching it) */
            uv_mutex_unlock(&A.prompt_lock);
            dot(ui, "me-dot", dt);
            cui_box(ui, .width = CUI_FILL) kit_text(ui, title, .medium = true, .nowrap = true);
            if (!A.by_service && kit_switch(ui, "me-switch", A.hosting)) app_hosting_set(!A.hosting);
        }
        uv_mutex_lock(&A.prompt_lock);
        uint64_t num = A.W.number;
        bool online = A.W.online;
        char code[160], rwhy[96];
        yb_snprintf(code, sizeof code, "%s", A.W.code);
        int refused = A.W.refused;
        yb_snprintf(rwhy, sizeof rwhy, "%s", A.W.refused_why);
        uv_mutex_unlock(&A.prompt_lock);
        bool on_platform = A.plat_has_cred && (A.by_service || A.hosting);
        static bool reenroll_ask;
        static int test_ref;   /* (tests: YREMOTE_TEST_REFUSED=key|wait: the card as when refused, nothing asked of the platform) */
        if (getenv("YREMOTE_TEST_REFUSED")) {
            on_platform = true;
            online = false;
            refused = !strcmp(getenv("YREMOTE_TEST_REFUSED"), "wait") ? YR_REFUSED_ENROLL : YR_REFUSED_KEY;
            if (refused == YR_REFUSED_ENROLL) yb_snprintf(rwhy, sizeof rwhy, "wait");
            if (getenv("YREMOTE_TEST_REENROLL_ASK") && test_ref++ == 1) reenroll_ask = true;
        }
        if (on_platform && !online && refused == YR_REFUSED_KEY) {   /* (the platform gave the number to another key) */
            cui_gap(ui, 6);
            kit_text(ui, S(STR_number_taken), .tone = KIT_TONE_WARNING, .small = true, .fill = true);
            cui_gap(ui, 4);
            if (!A.by_service && kit_button(ui, "reenroll", S(STR_reenroll), KIT_BUTTON_TINTED, true)) reenroll_ask = true;
        } else if (on_platform && refused == YR_REFUSED_ENROLL) {   /* (enrolling, held back: why, it tries again itself) */
            char t[200];
            if (!strcmp(rwhy, "wait")) yb_snprintf(t, sizeof t, "%s", S(STR_enroll_wait));
            else if (!strcmp(rwhy, "rate")) yb_snprintf(t, sizeof t, "%s", S(STR_enroll_rate));
            else SF(t, sizeof t, STR_enroll_refused, KIT_TS("why", rwhy));
            cui_gap(ui, 6);
            kit_text(ui, t, .tone = KIT_TONE_WARNING, .small = true, .fill = true);
        } else if (on_platform && num) {   /* (plans/08 Y2: what the other side types: the number, the code the first time) */
            char nt[32];
            number_text(num, nt, sizeof nt);
            cui_gap(ui, 6);
            kit_text(ui, online ? S(STR_number_label) : S(STR_plat_offline), .tone = online ? KIT_TONE_DIM : KIT_TONE_WARNING, .small = true);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                cui_box(ui, .width = CUI_FILL, .clip = true) key_text(ui, "me-num", nt, 17);
                char raw[24];
                yb_snprintf(raw, sizeof raw, "%llu", (unsigned long long)num);
                kit_copy_button(ui, "copy-num", raw);
            }
            cui_gap(ui, 4);
            kit_text(ui, S(STR_code_label), .tone = KIT_TONE_DIM, .small = true);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                cui_box(ui, .width = CUI_FILL, .clip = true) key_text(ui, "me-code", code[0] ? code : "—", 17);
                if (code[0]) kit_copy_button(ui, "copy-code", code);
                if (kit_icon_button(ui, CUI_ICON_REFRESH_CW, S(STR_new_code))) app_code_renew();
            }
        } else if (on_platform) {
            cui_gap(ui, 4);
            kit_text(ui, S(STR_getting_number), .tone = KIT_TONE_MUTED, .small = true, .fill = true);
        } else if (A.hosting) {
            char addr[96];
            yb_snprintf(addr, sizeof addr, "%s:%d", A.ip[0] ? A.ip : "127.0.0.1", YR_DIRECT_PORT);
            cui_gap(ui, 6);
            kit_text(ui, S(STR_address), .tone = KIT_TONE_DIM, .small = true);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                cui_box(ui, .width = CUI_FILL) kit_text(ui, addr, .mono = true, .nowrap = true);
                kit_copy_button(ui, "copy-addr", addr);
            }
            cui_gap(ui, 4);
            kit_text(ui, S(STR_key), .tone = KIT_TONE_DIM, .small = true);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                cui_box(ui, .width = CUI_FILL, .clip = true) key_text(ui, "me-key", A.key, 17);
                kit_copy_button(ui, "copy-key", A.key);
                if (kit_icon_button(ui, CUI_ICON_REFRESH_CW, S(STR_new_key))) app_key_renew();
            }
        } else {
            cui_gap(ui, 4);
            kit_text(ui, A.by_service ? S(STR_by_service_short) : A.host_err[0] ? A.host_err : S(STR_off_line),
                     .tone = A.host_err[0] && !A.by_service ? KIT_TONE_WARNING : KIT_TONE_MUTED, .small = true, .fill = true);
        }
        cui_gap(ui, 6);
        kit_separator(ui);
        cui_gap(ui, 2);
        uv_mutex_lock(&A.prompt_lock);
        int n = A.viewers;
        uv_mutex_unlock(&A.prompt_lock);
        char line[96];
        if (n) SF(line, sizeof line, STR_viewers_n, KIT_TN("n", n));
        else yb_snprintf(line, sizeof line, "%s", S(STR_me_settings));
        if (kit_nav_item(ui, "me-page", line, n ? CUI_ICON_EYE : CUI_ICON_SETTINGS, A.page == PAGE_ME)) A.page = PAGE_ME;
        if (reenroll_ask) {
            bool open = true, go = false;
            kit_dialog(ui, S(STR_reenroll), &open, .width = 400, .description = S(STR_reenroll_d)) {
                kit_dialog_footer(ui) {
                    cui_box(ui, .width = CUI_FILL) {}
                    if (kit_button(ui, "reenroll-no", S(STR_cancel), KIT_BUTTON_GHOST, true)) open = false;
                    if (kit_button(ui, "reenroll-yes", S(STR_reenroll), KIT_BUTTON_PRIMARY, true)) go = true;
                }
            }
            if (go) app_host_reenroll();
            if (go || !open) reenroll_ask = false;
        }
    }
}

static void tab_name(const conn_ui *c, char *out, size_t cap);
static void conn_stats(const conn_ui *c, yr_viewer_stats *st);
static void rename_open(const char *target, const char *shown);

/* a session's row: its name (and display), the path and delay; true when it was chosen (put in front or closed) */
static bool conn_row(cui_ctx *ui, int i, const char *id) {
    conn_ui *c = &A.conns[i];
    row_paint w;
    memset(&w, 0, sizeof w);
    tab_name(c, w.name, sizeof w.name);
    w.icon = CUI_ICON_MONITOR;
    w.selected = A.page == PAGE_CONN && i == A.front;
    w.closable = true;
    yr_viewer_stats st;
    conn_stats(c, &st);
    if (c->state == YR_VS_LIVE) {
        yb_snprintf(w.sub, sizeof w.sub, "%s · %d ms%s%s", path_text(st.path), st.rtt_ms > 0 ? st.rtt_ms : 0,
                    i != A.front ? " · " : "", i != A.front ? S(STR_paused) : "");
        w.tone = st.path == YR_PATH_P2P ? 1 : 2;
    } else {
        const char *wt = why_text(c->why);
        yb_snprintf(w.sub, sizeof w.sub, "%s%s%s", state_text(c), wt[0] ? " · " : "", wt);
        w.tone = c->state == YR_VS_REFUSED || c->state == YR_VS_CLOSED ? 3 : 2;
    }
    w.hovered = kit_hovering(ui, id);
    cui_canvas_result r = kit_painted(ui, id, CUI_FILL, CUI_PX(ROW_H), paint_row, &w, sizeof w);
    if (r.hovered) cui_set_cursor(ui, CUI_CURSOR_HAND);
    if (w.hovered && in_rect(cui_mouse_pos(ui), row_close_rect(r.rect))) kit_tooltip(ui, S(STR_disconnect), 0);
    bool chose = false;
    if (r.clicked && in_rect(cui_mouse_pos(ui), row_close_rect(r.rect))) { app_conn_close_later(i); chose = true; }
    else if (r.clicked) { app_front_set(i); A.page = PAGE_CONN; chose = true; }
    kit_context_menu(ui, id) {
        if (kit_menu_item(ui, S(STR_card_rename), .icon = CUI_ICON_PENCIL)) {
            rename_open(c->target, yr_cards_note(&A.cards, c->target)[0] ? yr_cards_note(&A.cards, c->target) : c->name);
        }
        if (kit_menu_item(ui, S(STR_disconnect), .icon = CUI_ICON_X, .danger = true)) app_conn_close_later(i);
    }
    return chose;
}

/* ---- the devices (docs/design/device-home.md): the saved cards, the recent ones, the account's others ---- */

/* a connection's numbers: the viewer's, or a demo session's made-up ones */
static void conn_stats(const conn_ui *c, yr_viewer_stats *st) {
    memset(st, 0, sizeof *st);
    if (c->v) yr_viewer_stats_get(c->v, st);
    else if (c->demo) { st->state = c->state; st->rtt_ms = c->demo_rtt; st->path = c->demo_path; }
}

/* the account's list asked again now (the worker merges asks: one listing at a time) */
static void list_now(void) {
    uv_mutex_lock(&A.prompt_lock);
    A.W.list_now = true;
    uv_mutex_unlock(&A.prompt_lock);
}

enum { GRP_SAVED = 0, GRP_RECENT, GRP_ACCOUNT, GRP_COUNT };
enum { ON_UNKNOWN = 0, ON_YES, ON_NO };
enum { ACT_RETURN = 0, ACT_CONNECT, ACT_CHECK, ACT_TRY, ACT_KEY, ACT_PAIR };

typedef struct {
    char target[128], name[160], sub[64];
    int group, card, recent, online, session, act;
    bool pinned;   /* saved as a card (the star); card >= 0 and not pinned: only named */
    int64_t last;
} dev_entry;
#define ENTRIES_MAX (CARDS_MAX + YR_RECENT_MAX + DEVICES_MAX)   /* every card, every recent one, the account's listed */
#define STATUS_FRESH_S 90   /* the account's list older than this (or none): every state unknown (device-home.md "在线探测") */

/* the account's computers as the worker last found them (or the demo's): their count, at most DEVICES_MAX */
static bool acct_more;
static int acct_devices(yr_device *out, uint64_t *me, uint64_t *when_us) {
    int n = 0;
    const yr_device *dd = app_demo_devices(&n);
    if (n) { memcpy(out, dd, (size_t)n * sizeof out[0]); *me = 0; *when_us = 0; return n; }
    uv_mutex_lock(&A.prompt_lock);
    n = A.W.acct ? A.W.ndevices : 0;
    memcpy(out, A.W.devices, (size_t)n * sizeof out[0]);
    *me = A.W.number;
    *when_us = A.W.devices_us;
    acct_more = A.W.devices_more;
    uv_mutex_unlock(&A.prompt_lock);
    return n;
}

static bool is_number(const char *t) {
    if (!t[0]) return false;
    for (; *t; t++) if (*t < '0' || *t > '9') return false;
    return true;
}

static int session_of(const char *target) {   /* a session open to it (the first): its index, -1 none */
    for (int i = 0; i < CONNS_MAX; i++) if (A.conns[i].used && !A.conns[i].closing && !strcmp(A.conns[i].target, target)) return i;
    return -1;
}

static int recent_of(const char *target) {
    for (int i = 0; i < A.recent.n; i++) if (!strcmp(A.recent.e[i].target, target)) return i;
    return -1;
}

/* the search: each word in the name, the target or the number as shown (spaces in it ignored) */
static bool contains_ci(const char *hay, const char *needle) {
    size_t n = strlen(needle);
    if (!n) return true;
    for (; *hay; hay++) {
        size_t k = 0;
        while (k < n && hay[k]) {
            char a = hay[k], b = needle[k];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            k++;
        }
        if (k == n) return true;
    }
    return false;
}
static bool entry_matches(const dev_entry *e, const char *q) {
    char nq[128];
    size_t o = 0;
    for (const char *s = q; *s && o + 1 < sizeof nq; s++) if (*s != ' ') nq[o++] = *s;
    nq[o] = 0;
    return !nq[0] || contains_ci(e->name, q) || contains_ci(e->target, nq);
}

static int entry_act(const dev_entry *e) {
    if (e->session >= 0) return ACT_RETURN;
    if (e->online == ON_NO) return ACT_CHECK;
    if (!is_number(e->target)) return app_secret_has(e->target) ? ACT_CONNECT : ACT_KEY;   /* (a key only when remembered by the system) */
    if (e->recent < 0) return ACT_PAIR;           /* (no keys pinned yet: the code the first time) */
    return e->online == ON_YES ? ACT_CONNECT : ACT_TRY;
}

/* every device once, in its group: the cards in their order, the other recent ones newest first, the account's others */
static int entries(dev_entry *out, int *online_n, int *acct_n, uint64_t *when_us) {
    static yr_device d[DEVICES_MAX];
    uint64_t me = 0;
    int nd = acct_devices(d, &me, when_us);
    /* (a state is only as good as the last list: past STATUS_FRESH_S, or one the reply did not say, unknown) */
    bool fresh = A.demo || (*when_us && yr_now_us() - *when_us < (uint64_t)STATUS_FRESH_S * 1000000u);
    *acct_n = nd;
    *online_n = 0;
    for (int i = 0; i < nd; i++) *online_n += fresh && d[i].online_known && d[i].online && d[i].number != me;
    int n = 0;
    for (int pass = 0; pass < GRP_COUNT; pass++) {
        int cnt = pass == GRP_SAVED ? A.cards.n : pass == GRP_RECENT ? A.recent.n : nd;
        for (int i = 0; i < cnt && n < ENTRIES_MAX; i++) {
            dev_entry *e = &out[n];
            memset(e, 0, sizeof *e);
            const char *nm = "";
            if (pass == GRP_SAVED) {
                if (!A.cards.e[i].pinned) continue;   /* (only named: shown where it is, recent or the account's) */
                yb_snprintf(e->target, sizeof e->target, "%s", A.cards.e[i].target);
                nm = A.cards.e[i].name;
            } else if (pass == GRP_RECENT) {
                yb_snprintf(e->target, sizeof e->target, "%s", A.recent.e[i].target);
                int ci = yr_cards_find(&A.cards, e->target);
                if (ci >= 0 && A.cards.e[ci].pinned) continue;
            } else {
                if (d[i].number == me && me) continue;   /* (this computer itself) */
                yb_snprintf(e->target, sizeof e->target, "%llu", (unsigned long long)d[i].number);
                int ci = yr_cards_find(&A.cards, e->target);
                if ((ci >= 0 && A.cards.e[ci].pinned) || recent_of(e->target) >= 0) continue;
                nm = d[i].name;
            }
            e->group = pass;
            e->card = yr_cards_find(&A.cards, e->target);
            e->pinned = e->card >= 0 && A.cards.e[e->card].pinned;
            if (e->card >= 0 && A.cards.e[e->card].note[0]) nm = A.cards.e[e->card].note;   /* (the person's name first) */
            e->recent = recent_of(e->target);
            e->session = session_of(e->target);
            if (e->recent >= 0) {
                e->last = A.recent.e[e->recent].last;
                if (!nm[0]) nm = A.recent.e[e->recent].name;
            }
            e->online = ON_UNKNOWN;
            if (is_number(e->target)) {
                uint64_t num = strtoull(e->target, NULL, 10);
                for (int k = 0; k < nd; k++)
                    if (d[k].number == num) {
                        if (fresh && d[k].online_known) e->online = d[k].online ? ON_YES : ON_NO;
                        if (!nm[0]) nm = d[k].name;
                    }
                number_text(num, e->sub, sizeof e->sub);
            } else yb_snprintf(e->sub, sizeof e->sub, "%s", e->target);
            yb_snprintf(e->name, sizeof e->name, "%s", nm[0] ? nm : e->sub);
            e->act = entry_act(e);
            n++;
        }
    }
    return n;
}

/* a device's card chosen (the card, its action, Return on it): one decision for every way in (device-home.md
 * "点卡片之后"). force: "connect anyway" from its menu (a fresh offline result not in the way) */
static void dev_open(cui_ctx *ui, const dev_entry *e, bool force) {
    if (e->session >= 0) { app_front_set(e->session); A.page = PAGE_CONN; return; }
    int used = 0;
    for (int i = 0; i < CONNS_MAX; i++) used += A.conns[i].used;
    if (used >= CONNS_MAX) { kit_toast(ui, S(STR_conns_full), 2); return; }
    if (e->online == ON_NO && !force) {
        list_now();
        kit_toast(ui, S(STR_offline_checking), 0);
        return;
    }
    /* (another target: what was typed for the last one never comes along: device-home.md "切换目标时清空") */
    yb_snprintf(A.target, sizeof A.target, "%s", e->target);
    memset(A.secret, 0, sizeof A.secret);
    memset(A.access, 0, sizeof A.access);
    A.remember = false;
    if (is_number(e->target) && !A.platform && !A.demo) {   /* (a number goes through a platform: none set yet) */
        kit_toast(ui, S(STR_need_platform), 0);
        A.page = PAGE_ME;
        return;
    }
    if (!is_number(e->target) && app_secret_get(e->target, A.secret, sizeof A.secret)) {
        if (A.demo) app_demo_open(e->target, e->name);
        else app_connect();
        memset(A.secret, 0, sizeof A.secret);
        return;
    }
    if (A.demo && e->act != ACT_KEY && e->act != ACT_PAIR) { app_demo_open(e->target, e->name); return; }
    if (!A.demo && (e->act == ACT_CONNECT || e->act == ACT_TRY || (force && e->recent >= 0 && is_number(e->target)))) { app_connect(); return; }
    A.page = PAGE_NEW;   /* (a key or the first code to type: the form, the field ready) */
    cui_request_component_focus(ui, cui_make_id(ui, "secret"));
}

/* ---- the monitor drawn on a card (the user's pick: a screen with hills, its colors by the target) ---- */

typedef struct { uint32_t sky0, sky1, hill0, hill1; } screen_look;
static const screen_look LOOKS[6] = {
    { 0xa9d6ffff, 0x5c9ff0ff, 0x3b7be0ff, 0x2457b8ff },   /* blue */
    { 0xb4f2deff, 0x5cc8b0ff, 0x2aa58cff, 0x187a68ff },   /* teal */
    { 0xffd6a8ff, 0xff9c72ff, 0xf07050ff, 0xc84848ff },   /* orange */
    { 0xe8d6ffff, 0xb79cf2ff, 0x8a6ae0ff, 0x6248c0ff },   /* purple */
    { 0xd2e8ffff, 0x8fb8f0ff, 0x5a88d8ff, 0x3a64b0ff },   /* light blue */
    { 0xe6eaf0ff, 0xbcc4d0ff, 0x9aa4b2ff, 0x7a8494ff },   /* grey: offline */
};
static int look_of(const char *target) {
    unsigned h = 0;
    for (const char *q = target; *q; q++) h = h * 31u + (unsigned char)*q;
    return (int)(h % 5);
}

/* the screen's picture in r: sky, sun, two hills (clipped to it) */
static void paint_scene(cui_ctx *ui, cui_rect r, int look, float radius) {
    const screen_look *l = &LOOKS[look];
    cui_push_clip(ui, r);
    cui_draw_rect_gradient(ui, r, CUI_CORNERS(radius), CUI_RGBA(l->sky0), CUI_RGBA(l->sky1));
    cui_draw_circle(ui, (cui_vec2){ r.x + r.w * 0.70f, r.y + r.h * 0.32f }, r.h * 0.13f, CUI_RGBA(0xffffffd8));
    cui_draw_circle(ui, (cui_vec2){ r.x + r.w * 0.22f, r.y + r.h * 1.30f }, r.h * 0.85f, CUI_RGBA(l->hill0));
    cui_draw_circle(ui, (cui_vec2){ r.x + r.w * 0.82f, r.y + r.h * 1.45f }, r.h * 0.90f, CUI_RGBA(l->hill1));
    cui_pop_clip(ui);
}

static void paint_monitor(cui_ctx *ui, cui_rect r, int look) {   /* r: 56 x 44 */
    cui_rect bez = { r.x, r.y, r.w, r.h - 8 };
    cui_draw_rect(ui, bez, CUI_CORNERS(4), CUI_RGBA(0x2b303bff));
    paint_scene(ui, (cui_rect){ bez.x + 2.5f, bez.y + 2.5f, bez.w - 5, bez.h - 5 }, look, 2);
    cui_draw_rect(ui, (cui_rect){ r.x + r.w / 2 - 3, bez.y + bez.h, 6, 5 }, CUI_CORNERS(0), CUI_RGBA(0x6c7584ff));
    cui_draw_rect(ui, (cui_rect){ r.x + r.w / 2 - 12, bez.y + bez.h + 5, 24, 3 }, CUI_CORNERS(1.5f), CUI_RGBA(0x8a93a3ff));
}

/* ---- a device's card ---- */

#define CARD_H 150.0f
typedef struct {
    char name[160], sub[64], state[48], foot[64], act[48];
    int look, tone;   /* tone: 1 online, 2 connected (the accent), 3 offline, 0 unknown (a ring) */
    bool hovered, mono;
} card_paint;

static void paint_card(cui_ctx *ui, cui_rect r, void *u) {
    const card_paint *c = u;
    const kit_palette *p = kit_pal();
    cui_draw_rect_border(ui, r, CUI_CORNERS(10), kit_c(p->popup_bg), kit_c(c->hovered ? p->popup_border : p->border), 1);
    if (c->hovered) cui_draw_rect(ui, (cui_rect){ r.x + 1, r.y + 1, r.w - 2, r.h - 2 }, CUI_CORNERS(9), kit_c(p->hover));
    float x = r.x + 16, y = r.y + 16;
    paint_monitor(ui, (cui_rect){ x, y, 56, 44 }, c->look);
    /* the state: a dot and its words right of the monitor */
    float sx = x + 68, sy = y + 18;
    cui_color tc = c->tone == 1 ? kit_c(p->git[KIT_GIT_ADDED]) : c->tone == 2 ? kit_c(p->accent) : kit_c(p->text_dim);
    if (c->tone == 0) cui_draw_rect_border(ui, (cui_rect){ sx, sy - 3, 7, 7 }, CUI_CORNERS(3.5f), CUI_RGBA(0), tc, 1.2f);
    else cui_draw_rect(ui, (cui_rect){ sx, sy - 3, 7, 7 }, CUI_CORNERS(3.5f), tc);
    cui_draw_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, (cui_vec2){ sx + 12, kit_text_top(ui, CUI_FONT_BODY, KIT_FONT_SMALL, sy - 10, 20) },
                  c->tone == 3 || c->tone == 0 ? kit_c(p->text_muted) : tc, c->state, -1);
    /* the name, the number or address */
    char fit[200];
    float tw = r.w - 32;
    kit_fit_text(ui, CUI_FONT_MEDIUM, 15, c->name, tw, false, fit, sizeof fit);
    cui_draw_text(ui, CUI_FONT_MEDIUM, 15, (cui_vec2){ x, kit_text_top(ui, CUI_FONT_MEDIUM, 15, r.y + 66, 22) }, kit_c(p->text), fit, -1);
    kit_fit_text(ui, CUI_FONT_MONO, KIT_FONT_SMALL, c->sub, tw, true, fit, sizeof fit);
    cui_draw_text(ui, CUI_FONT_MONO, KIT_FONT_SMALL, (cui_vec2){ x, kit_text_top(ui, CUI_FONT_MONO, KIT_FONT_SMALL, r.y + 89, 18) },
                  kit_c(p->text_muted), fit, -1);
    /* the foot: when it was last reached, what a click does */
    float fy = r.y + r.h - 38;
    cui_draw_rect(ui, (cui_rect){ x, fy, r.w - 32, 1 }, CUI_CORNERS(0), kit_c(p->border));
    float aw = cui_measure_text(ui, CUI_FONT_MEDIUM, KIT_FONT_SMALL, c->act, -1).width;
    float ax = r.x + r.w - 16 - 16 - aw;
    cui_color ac = kit_c(p->accent);
    cui_draw_text(ui, CUI_FONT_MEDIUM, KIT_FONT_SMALL, (cui_vec2){ ax, kit_text_top(ui, CUI_FONT_MEDIUM, KIT_FONT_SMALL, fy + 1, 37) }, ac, c->act, -1);
    cui_draw_icon(ui, CUI_ICON_ARROW_RIGHT, (cui_rect){ ax + aw + 2, fy + 1, 14, 37 }, 13, ac);
    kit_fit_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, c->foot, ax - x - 10, false, fit, sizeof fit);
    cui_draw_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, (cui_vec2){ x, kit_text_top(ui, CUI_FONT_BODY, KIT_FONT_SMALL, fy + 1, 37) },
                  kit_c(p->text_dim), fit, -1);
}

/* the star at a card's corner: filled in the warning's yellow when saved */
typedef struct { bool on, hovered; } star_paint;
static void paint_star(cui_ctx *ui, cui_rect r, void *u) {
    const star_paint *s = u;
    const kit_palette *p = kit_pal();
    if (s->hovered) cui_draw_rect(ui, r, CUI_CORNERS(6), kit_c(p->hover));
    cui_color c = s->on ? kit_c(p->warning) : kit_c(s->hovered ? p->text : p->text_muted);
    if (s->on) {   /* (filled: a five-pointed star as five triangles and the middle) */
        cui_vec2 o = { r.x + r.w / 2, r.y + r.h / 2 + 0.5f }, pt[10];
        for (int i = 0; i < 10; i++) {
            float a = -1.5707963f + (float)i * 0.6283185f, rad = i % 2 ? 3.1f : 7.2f;
            pt[i] = (cui_vec2){ o.x + rad * cosf(a), o.y + rad * sinf(a) };
        }
        cui_vec2 mid[5];
        for (int i = 0; i < 5; i++) {
            mid[i] = pt[2 * i + 1];
            cui_vec2 tri[3] = { pt[(2 * i + 9) % 10], pt[2 * i], pt[2 * i + 1] };
            cui_draw_polygon(ui, tri, 3, c);
        }
        cui_draw_polygon(ui, mid, 5, c);
    } else cui_draw_icon(ui, CUI_ICON_STAR, r, 15, c);
}

static void star_toggle(cui_ctx *ui, const dev_entry *e) {
    if (e->pinned) yr_cards_unpin(&A.cards, e->card);   /* (its name stays, if it has one) */
    else if (!yr_cards_add(&A.cards, e->target, e->name, (int64_t)time(NULL))) { kit_toast(ui, S(STR_cards_full), 2); return; }
    app_cards_save();
}

static void when_ago(int64_t t, char *out, size_t cap) {   /* "12 分钟前" within the hour, else when_text's */
    int64_t d = (int64_t)time(NULL) - t;
    if (t > 0 && d >= 0 && d < 60) yb_snprintf(out, cap, "%s", S(STR_just_now));
    else if (t > 0 && d >= 0 && d < 3600) SF(out, cap, STR_minutes_ago, KIT_TN("n", (int)(d / 60)));
    else when_text(t, out, cap);
}

/* a computer renamed (any card, a session): the person's name, kept in devices.json, never sent. "" back to its own */
static char rename_buf[64], rename_target[128], rename_own[160];
static bool rename_on;

static void rename_open(const char *target, const char *shown) {
    yb_snprintf(rename_target, sizeof rename_target, "%s", target);
    const char *note = yr_cards_note(&A.cards, target);
    yb_snprintf(rename_buf, sizeof rename_buf, "%s", note[0] ? note : shown);
    /* (its own name, for the placeholder: what it said when last reached, else the target) */
    int ci = yr_cards_find(&A.cards, target), ri = recent_of(target);
    const char *own = ci >= 0 && A.cards.e[ci].name[0] ? A.cards.e[ci].name : ri >= 0 ? A.recent.e[ri].name : target;
    yb_snprintf(rename_own, sizeof rename_own, "%s", own);
    rename_on = true;
}

static void rename_dialog(cui_ctx *ui) {
    static bool test_done;   /* (tests: YREMOTE_TEST_RENAME=<target>[=<name>]: its dialog open; with a name, saved so) */
    const char *tr = getenv("YREMOTE_TEST_RENAME");
    if (tr && !test_done && cui_time(ui) > 0.3) {
        test_done = true;
        char t[128];
        yb_snprintf(t, sizeof t, "%s", tr);
        char *eq = strchr(t, '=');
        if (eq) { *eq = 0; yr_cards_rename(&A.cards, t, eq + 1, (int64_t)time(NULL)); app_cards_save(); }
        else rename_open(t, t);
    }
    if (!rename_on) return;
    bool open = true;
    char d[240];
    SF(d, sizeof d, STR_rename_d, KIT_TS("name", rename_own));
    kit_dialog(ui, S(STR_rename_title), &open, .width = 380, .description = d) {
        int r = kit_input(ui, "rename", rename_buf, sizeof rename_buf, .placeholder = rename_own, .framed = true, .height = 32, .autofocus = true);
        kit_dialog_footer(ui) {
            cui_box(ui, .width = CUI_FILL) {}
            if (kit_button(ui, "rename-cancel", S(STR_cancel), KIT_BUTTON_GHOST, true)) open = false;
            if (kit_button(ui, "rename-save", S(STR_save), KIT_BUTTON_PRIMARY, true)) r |= CUI_SUBMITTED;
        }
        if (r & CUI_SUBMITTED) {
            /* (its own name typed back, or nothing: no name of the person's) */
            const char *nm = !strcmp(rename_buf, rename_own) ? "" : rename_buf;
            if (yr_cards_rename(&A.cards, rename_target, nm, (int64_t)time(NULL))) { app_cards_save(); open = false; }
            else kit_toast(ui, S(STR_cards_full), 2);
        }
    }
    if (!open) rename_on = false;
}

static void device_card(cui_ctx *ui, const dev_entry *e, int idx) {
    card_paint cp;
    memset(&cp, 0, sizeof cp);
    yb_snprintf(cp.name, sizeof cp.name, "%s", e->name);
    yb_snprintf(cp.sub, sizeof cp.sub, "%s", e->sub);
    if (e->session >= 0) {
        const conn_ui *c = &A.conns[e->session];
        yb_snprintf(cp.state, sizeof cp.state, "%s", c->state == YR_VS_LIVE ? S(STR_st_connected) : state_text(c));
        cp.tone = c->state == YR_VS_LIVE ? 2 : 0;
    } else {
        yb_snprintf(cp.state, sizeof cp.state, "%s", S(e->online == ON_YES ? STR_st_online : e->online == ON_NO ? STR_st_offline : STR_st_unknown));
        cp.tone = e->online == ON_YES ? 1 : e->online == ON_NO ? 3 : 0;
    }
    cp.look = e->online == ON_NO && e->session < 0 ? 5 : look_of(e->target);
    if (e->last > 0) {
        char w[48];
        when_ago(e->last, w, sizeof w);
        SF(cp.foot, sizeof cp.foot, STR_last_at, KIT_TS("when", w));
    } else yb_snprintf(cp.foot, sizeof cp.foot, "%s", S(STR_never_connected));
    static const str_id acts[] = { STR_act_return, STR_act_connect, STR_act_check, STR_act_try, STR_act_key, STR_act_pair };
    yb_snprintf(cp.act, sizeof cp.act, "%s", S(acts[e->act]));
    char id[48];
    yb_snprintf(id, sizeof id, "card-%s", e->target);
    cp.hovered = kit_hovering(ui, id);
    cui_box(ui, .dir = CUI_STACK, .width = CUI_FILL, .height = CUI_PX(CARD_H)) {
        cui_canvas_result r = kit_painted(ui, id, CUI_FILL, CUI_FILL, paint_card, &cp, sizeof cp);
        if (r.hovered) cui_set_cursor(ui, CUI_CURSOR_HAND);   /* (a card is one big button) */
        if (r.clicked) dev_open(ui, e, false);
        /* the star and the menu at its top right, each its own click and focus */
        cui_row(ui, .width = CUI_FILL, .height = CUI_PX(40), .pad_top = 10, .pad_right = 10, .gap = 2, .justify = CUI_JUSTIFY_END, .align = CUI_ALIGN_START) {
            star_paint sp = { e->pinned, false };
            char sid[56];
            yb_snprintf(sid, sizeof sid, "star-%s", e->target);
            sp.hovered = kit_hovering(ui, sid);
            cui_canvas_result sr = kit_painted(ui, sid, CUI_PX(26), CUI_PX(26), paint_star, &sp, sizeof sp);
            if (sr.hovered) cui_set_cursor(ui, CUI_CURSOR_HAND);
            if (sr.clicked) star_toggle(ui, e);
            if (sp.hovered) kit_tooltip(ui, S(e->pinned ? STR_star_remove : STR_star_add), 0);
            yb_snprintf(sid, sizeof sid, "more-%s", e->target);
            kit_dropdown(ui, sid, .icon = CUI_ICON_ELLIPSIS, .width = 200) {
                static const str_id acts2[] = { STR_act_return, STR_act_connect, STR_act_check, STR_act_try, STR_act_key, STR_act_pair };
                if (kit_menu_item(ui, S(acts2[e->act]), .icon = CUI_ICON_ARROW_RIGHT)) dev_open(ui, e, false);
                if (e->online == ON_NO && e->session < 0 && kit_menu_item(ui, S(STR_card_try_anyway))) dev_open(ui, e, true);
                kit_menu_separator(ui);
                if (kit_menu_item(ui, S(STR_card_rename), .icon = CUI_ICON_PENCIL)) rename_open(e->target, e->name);
                if (kit_menu_item(ui, S(e->pinned ? STR_star_remove : STR_star_add), .icon = CUI_ICON_STAR)) star_toggle(ui, e);
                if (kit_menu_item(ui, S(STR_card_copy), .icon = CUI_ICON_CLIPBOARD)) app_copy_text(e->target);
                if (!is_number(e->target) && app_secret_has(e->target) && kit_menu_item(ui, S(STR_key_forget), .icon = CUI_ICON_KEY_ROUND))
                    app_secret_del(e->target);
                if (e->recent >= 0 && kit_menu_item(ui, S(STR_forget), .icon = CUI_ICON_X, .danger = true)) {
                    yr_recent_forget(&A.recent, e->recent);
                    app_recent_save();
                }
            }
        }
    }
    (void)idx;
}

/* a group's heading: its name and count */
static void group_head(cui_ctx *ui, const char *text, int n) {
    char t[96];
    yb_snprintf(t, sizeof t, "%s  %d", text, n);
    cui_box(ui, .width = CUI_FILL, .pad_top = 8) kit_text(ui, t, .medium = true);
}

static void devices_page(cui_ctx *ui, float pw) {
    static dev_entry all[ENTRIES_MAX];
    int online = 0, acct = 0;
    uint64_t when_us = 0;
    int n = entries(all, &online, &acct, &when_us);
    if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_K)) cui_request_component_focus(ui, cui_make_id(ui, "dev-search"));
    cui_scroll(ui, .id = "dev-scroll", .width = CUI_FILL, .height = CUI_FILL) {
        cui_column(ui, .width = CUI_FILL, .pad_x = 28, .pad_top = 22, .pad_bottom = 28, .gap = 14) {
            static const str_id titles[3] = { STR_nav_all, STR_nav_saved, STR_nav_recent };
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .gap = 8) {
                cui_box(ui, .width = CUI_FILL) kit_title(ui, S(titles[A.home_filter]));
                if (kit_button(ui, "dev-refresh", S(STR_refresh), KIT_BUTTON_NEUTRAL, true)) list_now();
                if (kit_button(ui, "dev-new", S(STR_new_connection), KIT_BUTTON_PRIMARY, true)) {
                    A.page = PAGE_NEW;
                    cui_request_component_focus(ui, cui_make_id(ui, "target"));
                }
            }
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .gap = 12) {
                cui_box(ui, .width = CUI_PX(340)) kit_search_field(ui, "dev-search", A.search, sizeof A.search, S(STR_search_devices), false, NULL);
                cui_box(ui, .width = CUI_FILL) {}
                char st[160], w[48];
                int ago = when_us ? (int)((yr_now_us() - when_us) / 1000000u) : 0;
                if (A.demo || (when_us && ago < 3)) yb_snprintf(w, sizeof w, "%s", S(STR_updated_now));
                else if (when_us) SF(w, sizeof w, STR_updated_ago, KIT_TN("s", ago));
                if (when_us && ago >= STATUS_FRESH_S && !A.demo) SF(st, sizeof st, STR_status_stale, KIT_TN("s", ago));
                else if (A.demo || when_us) SF(st, sizeof st, STR_online_summary, KIT_TN("n", online), KIT_TS("when", w));
                else yb_snprintf(st, sizeof st, "%s", S(STR_status_no_account));
                kit_text(ui, st, .tone = KIT_TONE_DIM, .small = true, .nowrap = true);
                if (when_us) cui_request_wakeup(ui, 1.0f);
            }
            if (acct_more && !A.demo) {
                char mt[120];
                SF(mt, sizeof mt, STR_devices_more, KIT_TN("n", DEVICES_MAX));
                kit_text(ui, mt, .tone = KIT_TONE_DIM, .small = true);
            }
            static bool test_opened;   /* (tests: YREMOTE_TEST_OPEN=<target>: its card chosen once, as a click on it) */
            if (getenv("YREMOTE_TEST_OPEN") && !test_opened && cui_time(ui) > 0.5)
                for (int i = 0; i < n && !test_opened; i++)
                    if (!strcmp(all[i].target, getenv("YREMOTE_TEST_OPEN"))) { test_opened = true; dev_open(ui, &all[i], false); }
            int shown = 0;
            for (int g = 0; g < GRP_COUNT; g++) {
                if (A.home_filter == HOME_SAVED && g != GRP_SAVED) continue;
                int cnt = 0;
                for (int i = 0; i < n; i++) {
                    bool in = all[i].group == g && (A.home_filter != HOME_RECENT || all[i].recent >= 0);
                    cnt += in && entry_matches(&all[i], A.search);
                }
                if (!cnt) continue;
                shown += cnt;
                static const str_id gn[GRP_COUNT] = { STR_nav_saved, STR_nav_recent, STR_grp_account };
                group_head(ui, S(gn[g]), cnt);
                int cols = (int)((pw - 56 + 14) / (260 + 14));   /* (cards at least 260 wide; a lone one keeps its width) */
                cui_box(ui, .dir = CUI_GRID, .width = CUI_FILL, .columns = cols < 1 ? 1 : cols, .gap = 14) {
                    for (int i = 0; i < n; i++) {
                        if (all[i].group != g || !entry_matches(&all[i], A.search)) continue;
                        if (A.home_filter == HOME_RECENT && all[i].recent < 0) continue;
                        device_card(ui, &all[i], i);
                    }
                }
            }
            if (!shown && A.search[0]) {
                cui_gap(ui, 40);
                if (kit_empty(ui, S(STR_no_match), CUI_ICON_SEARCH, NULL, S(STR_clear_search))) A.search[0] = 0;
            } else if (!shown) {
                cui_gap(ui, 40);
                if (kit_empty(ui, S(STR_devices_empty), CUI_ICON_MONITOR, S(STR_devices_empty_d), S(STR_new_connection))) {
                    A.page = PAGE_NEW;
                    cui_request_component_focus(ui, cui_make_id(ui, "target"));
                }
            }
        }
    }
    for (int i = 0; A.host && i < cui_dropped_file_count(ui); i++) yr_host_send_file(A.host, cui_dropped_file(ui, i));
}

/* a page's row in the sidebar with a count at its right (kit_nav_item's look) */
typedef struct { char label[64], count[16]; const char *icon; bool selected, hovered; } nav_paint;
static void paint_nav(cui_ctx *ui, cui_rect r, void *u) {
    const nav_paint *n = u;
    const kit_palette *p = kit_pal();
    kit_item_band(ui, r, n->selected, true, n->hovered);
    cui_draw_icon(ui, n->icon, (cui_rect){ r.x + 10, r.y, 18, r.h }, 16, kit_c(n->selected ? p->accent : p->text_muted));
    cui_draw_text(ui, CUI_FONT_BODY, KIT_FONT, (cui_vec2){ r.x + 38, kit_text_top(ui, CUI_FONT_BODY, KIT_FONT, r.y, r.h) },
                  kit_c(p->text), n->label, -1);
    if (n->count[0]) {
        float w = cui_measure_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, n->count, -1).width;
        cui_draw_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, (cui_vec2){ r.x + r.w - 10 - w, kit_text_top(ui, CUI_FONT_BODY, KIT_FONT_SMALL, r.y, r.h) },
                      kit_c(n->selected ? p->accent : p->text_dim), n->count, -1);
    }
}
static bool nav_count(cui_ctx *ui, const char *id, const char *label, const char *icon, int count, bool selected) {
    nav_paint n;
    memset(&n, 0, sizeof n);
    yb_snprintf(n.label, sizeof n.label, "%s", label);
    if (count >= 0) yb_snprintf(n.count, sizeof n.count, "%d", count);
    n.icon = icon;
    n.selected = selected;
    n.hovered = kit_hovering(ui, id);
    cui_canvas_result r = kit_painted(ui, id, CUI_FILL, CUI_PX(32), paint_nav, &n, sizeof n);
    if (r.hovered) cui_set_cursor(ui, CUI_CURSOR_HAND);
    return r.clicked;
}

/* the sessions open now: each a row (its name and display, the path and delay); a click puts it in front, its x
 * (on hover) disconnects only it. Shared by the sidebar and the fullscreen edge's */
static bool session_rows(cui_ctx *ui, const char *prefix) {
    bool chose = false;
    int n = 0;
    for (int i = 0; i < CONNS_MAX; i++) n += A.conns[i].used;
    char h[64], id[32];
    SF(h, sizeof h, STR_sessions_n, KIT_TN("n", n), KIT_TN("max", CONNS_MAX));
    cui_row(ui, .width = CUI_FILL, .pad_left = 10, .pad_top = 12, .pad_bottom = 2, .align = CUI_ALIGN_CENTER) {
        cui_box(ui, .width = CUI_FILL) kit_text(ui, h, .tone = KIT_TONE_DIM, .small = true);
        if (kit_icon_button(ui, CUI_ICON_PLUS, S(STR_tab_add_device))) {
            A.page = PAGE_NEW;
            cui_request_component_focus(ui, cui_make_id(ui, "target"));
            chose = true;
        }
    }
    for (int i = 0; i < CONNS_MAX; i++) {
        if (!A.conns[i].used) continue;
        yb_snprintf(id, sizeof id, "%s-%d", prefix, i);
        if (conn_row(ui, i, id)) chose = true;
    }
    return chose;
}

static void sidebar(cui_ctx *ui) {
    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .pad_x = 8, .pad_bottom = 8) {
        /* the first row: the window's buttons (macOS: drawn by the system over this card), the empty part moves the window */
        cui_row(ui, .width = CUI_FILL, .height = CUI_PX(KIT_TOP_BAR), .align = CUI_ALIGN_CENTER) {
            cui_canvas_result r = cui_canvas(ui, "side-drag", CUI_FILL, CUI_FILL, NULL, NULL, 0);
            if (r.pressed) cui_app_drag_window(NULL);
            if (kit_icon_button(ui, CUI_ICON_PANEL_LEFT, S(STR_hide_sidebar))) A.sidebar = false;
        }
        cui_scroll(ui, .id = "side-scroll", .width = CUI_FILL, .height = CUI_FILL, .fade_edges = true) {
            me_card(ui);
            cui_gap(ui, 8);
            static dev_entry all[ENTRIES_MAX];
            int online = 0, acct = 0;
            uint64_t wu = 0;
            int n = entries(all, &online, &acct, &wu), nrec = 0;
            for (int i = 0; i < n; i++) nrec += all[i].recent >= 0;
            static const char *const icons[3] = { CUI_ICON_LAYOUT_DASHBOARD, CUI_ICON_STAR, CUI_ICON_HISTORY };
            static const str_id names[3] = { STR_nav_all, STR_nav_saved, STR_nav_recent };
            int counts[3] = { n, yr_cards_pinned(&A.cards), nrec };
            for (int f = 0; f < 3; f++) {
                char id[16];
                yb_snprintf(id, sizeof id, "nav-%d", f);
                if (nav_count(ui, id, S(names[f]), icons[f], counts[f], A.page == PAGE_HOME && A.home_filter == f)) {
                    A.page = PAGE_HOME;
                    A.home_filter = f;
                }
            }
            if (kit_nav_item(ui, "new-conn", S(STR_new_connection), CUI_ICON_PLUS, A.page == PAGE_NEW)) {
                A.page = PAGE_NEW;
                cui_request_component_focus(ui, cui_make_id(ui, "target"));
            }
            int nc = 0;
            for (int i = 0; i < CONNS_MAX; i++) nc += A.conns[i].used;
            if (nc) session_rows(ui, "conn");
        }
    }
}

/* ---- the connect page ---- */

static void new_page(cui_ctx *ui) {
    cui_scroll(ui, .id = "home-scroll", .width = CUI_FILL, .height = CUI_FILL) {
        cui_column(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .pad_x = 24, .pad_top = 72, .pad_bottom = 32, .gap = 36) {
            cui_column(ui, .width = CUI_FILL, .max_width = FORM_W, .gap = 8) {
                kit_title(ui, S(STR_connect_to));
                kit_text(ui, S(STR_connect_hint), .tone = KIT_TONE_MUTED, .fill = true);
                cui_gap(ui, 8);
                int go = 0;
                go |= kit_input(ui, "target", A.target, sizeof A.target, .placeholder = S(A.platform ? STR_host_field2 : STR_host_field),
                                .framed = true, .height = 34);
                go |= kit_input(ui, "secret", A.secret, sizeof A.secret, .placeholder = S(A.platform ? STR_key_field2 : STR_key_field),
                                .framed = true, .height = 34);
                if (A.want_access) {
                    go |= kit_input(ui, "access", A.access, sizeof A.access, .placeholder = S(STR_pw_field), .framed = true, .height = 34,
                                    .password = true);
                    kit_checkbox(ui, "remember-pw", S(STR_remember_pw), &A.remember);
                } else if (kit_link(ui, "want-access", S(STR_has_pw))) {
                    A.want_access = true;
                    cui_request_component_focus(ui, cui_make_id(ui, "access"));
                }
                int fc = A.target[0] ? yr_cards_find(&A.cards, A.target) : -1;
                if (A.target[0] && (fc < 0 || !A.cards.e[fc].pinned)) kit_checkbox(ui, "save-card", S(STR_save_card_box), &A.save_card_now);
                if (strchr(A.target, ':') && app_secrets_available()) {   /* (direct: its key kept only when asked, by the system) */
                    kit_checkbox(ui, "remember-key", S(STR_remember_key_box), &A.remember_key);
                    if (A.remember_key) kit_text(ui, S(STR_remember_key_note), .tone = KIT_TONE_DIM, .small = true, .fill = true);
                }
                cui_gap(ui, 4);
                cui_row(ui, .width = CUI_FILL, .justify = CUI_JUSTIFY_END) {
                    if (kit_button(ui, "connect", S(STR_connect), KIT_BUTTON_PRIMARY, A.target[0] != 0)) go |= CUI_SUBMITTED;
                }
                if ((go & CUI_SUBMITTED) && A.target[0]) {
                    if (is_number(A.target) && !A.platform && !A.demo) { kit_toast(ui, S(STR_need_platform), 0); A.page = PAGE_ME; }
                    else if (A.demo) {
                        int before = -1;
                        for (int i = 0; i < CONNS_MAX && before < 0; i++) if (!A.conns[i].used) before = i;
                        app_demo_open(A.target, A.target);
                        if (before >= 0) {   /* (a demo's boxes, as app_connect takes them) */
                            if (strchr(A.target, ':') && A.remember_key) yb_snprintf(A.conns[before].save_key, sizeof A.conns[before].save_key, "%s", A.secret);
                            A.conns[before].save_card = A.save_card_now;
                            A.conns[before].in_recent = false;
                        }
                        A.remember_key = A.save_card_now = false;
                        memset(A.secret, 0, sizeof A.secret);
                    } else app_connect();
                }
            }
        }
    }
    /* (nobody in front, someone connected here: files dropped go to them, files.md) */
    for (int i = 0; A.host && i < cui_dropped_file_count(ui); i++) yr_host_send_file(A.host, cui_dropped_file(ui, i));
}

/* ---- the computer in front ---- */

typedef struct { char text[160]; int tone; } chip_paint;
static void paint_chip(cui_ctx *ui, cui_rect r, void *u) {
    const chip_paint *c = u;
    const kit_palette *p = kit_pal();
    cui_draw_rect_border(ui, r, CUI_CORNERS(r.h / 2), kit_c(p->group_bg), kit_c(p->border), 1);
    float x = r.x + 10;
    if (c->tone) { cui_draw_rect(ui, (cui_rect){ x, r.y + r.h / 2 - 3, 6, 6 }, CUI_CORNERS(3), tone(c->tone)); x += 11; }
    cui_draw_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, (cui_vec2){ x, kit_text_top(ui, CUI_FONT_BODY, KIT_FONT_SMALL, r.y, r.h) },
                  kit_c(p->text_muted), c->text, -1);
}
static cui_canvas_result chip(cui_ctx *ui, const char *id, const char *text, int t, float most) {
    chip_paint c;
    memset(&c, 0, sizeof c);
    yb_snprintf(c.text, sizeof c.text, "%s", text);
    c.tone = t;
    float w = cui_measure_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, c.text, -1).width + 20 + (t ? 11 : 0);
    if (w > most) w = most;
    return cui_canvas(ui, id, CUI_PX(w), CUI_PX(24), paint_chip, &c, sizeof c);
}

/* ---- the connection's details: the status chip's hover card, and the picture's corner (A.stats_corner) ---- */

#define DETAIL_ROWS 11
typedef struct { char k[40], v[72]; } detail_row;

/* the rows for a connection (labels in the interface's words): their count */
static int details(const conn_ui *c, const yr_viewer_stats *st, detail_row *d) {
    int n = 0;
#define ROW(key, ...) do { yb_snprintf(d[n].k, sizeof d[n].k, "%s", S(key)); yb_snprintf(d[n].v, sizeof d[n].v, __VA_ARGS__); n++; } while (0)
    ROW(STR_d_path, "%s", path_text_long(st->path));
    ROW(STR_d_rtt, "%d ms", st->rtt_ms > 0 ? st->rtt_ms : 0);
    ROW(STR_d_fps, "%.0f fps", c->fps);
    ROW(STR_d_rate, "%.2f Mbit/s", c->mbps);
    if (c->view.w && c->view.h) ROW(STR_d_picture, "%d × %d", c->view.w, c->view.h);
    ROW(STR_d_codec, "%s%s", c->codec == YR_CODEC_HEVC ? "HEVC" : c->codec == YR_CODEC_H264 ? "H.264" : "VP9",
        c->chroma == YR_CHROMA_444 ? " 4:4:4" : " 4:2:0");
    static const str_id qn[3] = { STR_q_smooth, STR_q_sharp, STR_q_original };
    int q = c->v ? yr_viewer_mode_get(c->v) : 1;
    ROW(STR_d_quality, "%s", S(qn[q >= 0 && q <= 2 ? q : 1]));
    ROW(STR_d_decode, "%.1f ms", st->decode_p50);
    if (st->inputs_seen) ROW(STR_d_input, "%.0f ms (%.0f ms max)", st->input_p50, st->input_max);
    ROW(STR_d_loss, "%llu / %llu", (unsigned long long)st->losses_told, (unsigned long long)st->skipped);
    double tot = c->view.last_total_ms;   /* (capture -> decoded holds only on one clock, this computer's own) */
    if (tot > 0 && tot < 2000) ROW(STR_d_total, "%.1f ms", tot);
#undef ROW
    return n;
}

/* the rows in the picture's bottom right: a grey see-through card over the picture (cui_paint_overlay: it takes no
 * input, the pointer still reaches the picture) */
typedef struct { cui_rect pic; detail_row rows[DETAIL_ROWS]; int n; } corner_paint;
static void paint_corner(cui_ctx *ui, cui_rect win, void *u) {
    (void)win;
    const corner_paint *cp = u;
    float kw = 0, vw = 0, lh = KIT_FONT_SMALL + 6;
    for (int i = 0; i < cp->n; i++) {
        float a = cui_measure_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, cp->rows[i].k, -1).width;
        float b = cui_measure_text(ui, CUI_FONT_MONO, KIT_FONT_SMALL, cp->rows[i].v, -1).width;
        if (a > kw) kw = a;
        if (b > vw) vw = b;
    }
    float pad = 10, bw = pad * 2 + kw + 14 + vw, bh = pad * 2 + lh * (float)cp->n - 6;
    if (bw > cp->pic.w - 16 || bh > cp->pic.h - 16) return;   /* (a picture too small for it) */
    cui_rect r = { cp->pic.x + cp->pic.w - bw - 10, cp->pic.y + cp->pic.h - bh - 10, bw, bh };
    cui_draw_rect(ui, r, CUI_CORNERS(8), CUI_RGBA(0x2023297a));   /* (grey, see-through: the picture shows under it) */
    for (int i = 0; i < cp->n; i++) {
        float y = r.y + pad + lh * (float)i;
        cui_draw_text(ui, CUI_FONT_BODY, KIT_FONT_SMALL, (cui_vec2){ r.x + pad, y }, CUI_RGBA(0xc4c8d0e6), cp->rows[i].k, -1);
        cui_draw_text(ui, CUI_FONT_MONO, KIT_FONT_SMALL, (cui_vec2){ r.x + pad + kw + 14, y }, CUI_RGBA(0xeef0f4f0), cp->rows[i].v, -1);
    }
}

/* the picture's frame rate and bit rate, from the stats once a second */
static void rates(conn_ui *c, const yr_viewer_stats *st) {
    double now = (double)yr_now_us() / 1e6;
    if (c->rate_t <= 0) { c->rate_t = now; c->rate_frames = st->decoded; c->rate_bytes = st->bytes_in; return; }
    double dt = now - c->rate_t;
    if (dt < 1) return;
    c->fps = (float)((double)(st->decoded - c->rate_frames) / dt);
    c->mbps = (float)((double)(st->bytes_in - c->rate_bytes) * 8 / dt / 1e6);
    c->rate_t = now;
    c->rate_frames = st->decoded;
    c->rate_bytes = st->bytes_in;
}

/* ---- the connection's strip (plans/11 T1-T5): its tabs, its state, its security card and its control center ---- */

/* a tab's words: the computer's name and its display */
static void tab_name(const conn_ui *c, char *out, size_t cap) {
    char name[128];
    const char *note = yr_cards_note(&A.cards, c->target);
    uv_mutex_lock(&A.prompt_lock);
    yb_snprintf(name, sizeof name, "%s", note[0] ? note : c->name);
    uv_mutex_unlock(&A.prompt_lock);
    yr_display ds[YR_DISPLAYS_MAX];
    int cur = 0, nd = c->v && c->state == YR_VS_LIVE ? yr_viewer_displays(c->v, ds, YR_DISPLAYS_MAX, &cur) : 0;
    if (nd > 0) SF(out, cap, STR_tab_name, KIT_TS("name", name), KIT_TN("n", (c->want_display >= 0 ? c->want_display : cur) + 1));
    else yb_snprintf(out, cap, "%s", name);
}

/* the signal: three bars by the round trip and the losses, lit as many as it is good */
typedef struct { int bars; cui_color on, off; } signal_paint;
static void paint_signal(cui_ctx *ui, cui_rect r, void *u) {
    const signal_paint *s = u;
    for (int i = 0; i < 3; i++) {
        float h = 5 + 3.0f * (float)i, x = r.x + 2 + 5.0f * (float)i;
        cui_draw_rect(ui, (cui_rect){ x, r.y + r.h / 2 + 6 - h, 3, h }, CUI_CORNERS(1), i < s->bars ? s->on : s->off);
    }
}
static int signal_bars(const yr_viewer_stats *st) {
    if (st->state != YR_VS_LIVE) return 0;
    int rtt = st->rtt_ms > 0 ? st->rtt_ms : 0;
    int bars = rtt < 60 ? 3 : rtt < 160 ? 2 : 1;
    if (st->losses_told > 20 && bars > 1) bars--;   /* (losses told the host: frames that did not come) */
    return bars;
}

/* the tiers of the quality menu (T4): the rate at most each, 0 the path's own */
typedef struct { str_id name, desc; uint32_t kbps; int mode; } tier_row;
static const tier_row TIERS[] = {
    { STR_t_auto, STR_t_auto_d, 0, YR_Q_SHARP },
    { STR_t_original, STR_t_original_d, 0, YR_Q_ORIGINAL },
    { STR_t_ultra, STR_t_ultra_d, 20000, YR_Q_SHARP },
    { STR_t_hd, STR_t_hd_d, 8000, YR_Q_SHARP },
};
static int tier_of(const yr_view_ask *a, int mode) {
    if (mode == YR_Q_ORIGINAL && !a->cap_kbps) return 1;
    for (int i = 0; i < (int)YR_COUNT(TIERS); i++) if (TIERS[i].mode == mode && TIERS[i].kbps == a->cap_kbps) return i;
    return (int)YR_COUNT(TIERS);   /* (custom) */
}

/* the security card's state (T5): green when what the host can do is on, else "needs attention" */
static bool secure_now(const yr_view_ask *a, unsigned feat) {
    bool any = (feat & (YR_FEAT_MUTE | YR_FEAT_LOCK)) != 0;
    return any && (!(feat & YR_FEAT_MUTE) || a->mute) && (!(feat & YR_FEAT_LOCK) || a->lock);
}

static void security_items(cui_ctx *ui, conn_ui *c) {
    yr_view_ask a;
    unsigned feat = 0;
    yr_viewer_ask_get(c->v, &a, &feat);
    yr_view_ask was = a;
    kit_setting_begin_ex(ui, "sec-mute", S(STR_sec_mute),
                         &(kit_setting_opts){ .description = feat & YR_FEAT_MUTE ? S(STR_sec_mute_d) : S(STR_sec_cannot) });
    if (feat & YR_FEAT_MUTE) { if (kit_switch(ui, "sec-mute-sw", a.mute)) a.mute = !a.mute; }
    kit_setting_end(ui);
    kit_setting_begin_ex(ui, "sec-lock", S(STR_sec_lock),
                         &(kit_setting_opts){ .description = feat & YR_FEAT_LOCK ? S(STR_sec_lock_d) : S(STR_sec_cannot) });
    if (feat & YR_FEAT_LOCK) { if (kit_switch(ui, "sec-lock-sw", a.lock)) a.lock = !a.lock; }
    kit_setting_end(ui);
    kit_setting_begin_ex(ui, "sec-privacy", S(STR_sec_privacy), &(kit_setting_opts){ .description = S(STR_sec_privacy_d) });
    kit_setting_end(ui);
    if (memcmp(&a, &was, sizeof a)) yr_viewer_ask(c->v, &a);
}

enum { CC_DISPLAYS = 0, CC_QUALITY, CC_WINDOW, CC_SOUND, CC_SECURITY, CC_TOOLS, CC_COUNT };

static void cc_displays(cui_ctx *ui, conn_ui *c) {
    yr_display ds[YR_DISPLAYS_MAX];
    int cur = 0, nd = c->v ? yr_viewer_displays(c->v, ds, YR_DISPLAYS_MAX, &cur) : 0;
    for (int i = 0; i < nd; i++) {
        char item[96];
        SF(item, sizeof item, STR_display_item, KIT_TN("n", i + 1), KIT_TN("width", ds[i].w), KIT_TN("height", ds[i].h), KIT_TS("main", ds[i].main ? S(STR_display_main) : ""));
        if (kit_menu_item(ui, item, .checked = i == cur, .icon = CUI_ICON_MONITOR) && i != cur) yr_viewer_display(c->v, i);
    }
    if (nd > 1 && kit_menu_item(ui, S(STR_cc_next_display), .shortcut = "⌥⌘N")) yr_viewer_display(c->v, (cur + 1) % nd);
}

static void cc_quality(cui_ctx *ui, int i) {
    conn_ui *c = &A.conns[i];
    yr_view_ask a;
    unsigned feat = 0;
    yr_viewer_ask_get(c->v, &a, &feat);
    yr_view_ask was = a;
    int mode = yr_viewer_mode_get(c->v), t = tier_of(&a, mode);
    for (int k = 0; k < (int)YR_COUNT(TIERS); k++)
        if (kit_menu_item(ui, S(TIERS[k].name), .checked = k == t, .shortcut = S(TIERS[k].desc))) {
            a.cap_kbps = TIERS[k].kbps;
            if (mode != TIERS[k].mode) yr_viewer_mode(c->v, TIERS[k].mode);
        }
    static float custom = 12;   /* (Mbit/s: the custom tier's) */
    char cd[48];
    SF(cd, sizeof cd, STR_t_custom_d, KIT_TN("mbps", (int)custom));
    if (kit_menu_item(ui, S(STR_t_custom), .checked = t == (int)YR_COUNT(TIERS), .shortcut = cd)) a.cap_kbps = (uint32_t)custom * 1000;
    if (t == (int)YR_COUNT(TIERS)) {   /* (custom: its rate on a slider, 1..50 Mbit/s) */
        cui_row(ui, .width = CUI_FILL, .pad_x = 10) {
            if (cui_slider_ex(ui, "custom-rate", &custom, 1, 50, &(cui_slider_opts){ .step = 1, .width = CUI_FILL }) && t == (int)YR_COUNT(TIERS))
                a.cap_kbps = (uint32_t)custom * 1000;
        }
    }
    kit_text(ui, S(STR_t_note), .tone = KIT_TONE_MUTED, .small = true, .fill = true);
    kit_menu_separator(ui);
    kit_text(ui, S(STR_cc_fps), .tone = KIT_TONE_DIM, .small = true);
    static const uint16_t fpss[2] = { 60, 30 };
    for (int k = 0; k < 2; k++) {
        char f[16];
        yb_snprintf(f, sizeof f, "%u fps", fpss[k]);
        if (kit_menu_item(ui, f, .checked = (a.fps ? a.fps : 60) == fpss[k])) a.fps = fpss[k] == 60 ? 0 : fpss[k];
    }
    kit_menu_separator(ui);
    kit_text(ui, S(STR_cc_color), .tone = KIT_TONE_DIM, .small = true);
    bool can444 = (feat & YR_FEAT_444) != 0;
    if (kit_menu_item(ui, S(STR_c_normal), .checked = a.chroma != YR_VIEW_CH_444)) a.chroma = YR_VIEW_CH_420;
    if (kit_menu_item(ui, S(STR_c_true), .checked = a.chroma == YR_VIEW_CH_444, .disabled = !can444,
                      .shortcut = can444 ? NULL : S(STR_c_true_no)))
        a.chroma = YR_VIEW_CH_444;
    kit_menu_separator(ui);
    if (kit_menu_item(ui, S(STR_cc_relay), .checked = c->relayed, .shortcut = S(STR_cc_relay_d))) app_conn_reopen(i, !c->relayed);
    if (c->v && memcmp(&a, &was, sizeof a)) yr_viewer_ask(c->v, &a);
}

static void cc_tools(cui_ctx *ui, conn_ui *c) {
    unsigned feat = 0;
    yr_view_ask a;
    yr_viewer_ask_get(c->v, &a, &feat);
    if (kit_menu_item(ui, S(STR_sas), .icon = CUI_ICON_KEYBOARD, .disabled = !(feat & YR_FEAT_SAS) || !c->view.control)) yr_viewer_sas(c->v);
    if (kit_menu_item(ui, S(STR_clip_sync), .icon = CUI_ICON_CLIPBOARD, .checked = A.clip_on)) A.clip_on = !A.clip_on;
    if (kit_menu_item(ui, S(STR_send_file), .icon = CUI_ICON_UPLOAD)) {
        char path[1100];
        if (cui_app_file_dialog(A.app, &(cui_file_dialog_opts){ .kind = CUI_FILE_OPEN, .title = S(STR_choose_file) }, path, sizeof path))
            yr_viewer_send_file(c->v, path);
    }
    if (c->view.control) {
        if (kit_menu_item(ui, S(STR_view_only), .checked = c->view.view_only)) c->view.view_only = true;
        if (kit_menu_item(ui, S(STR_control), .checked = !c->view.view_only)) c->view.view_only = false;
        static const str_id kn[YR_KM_PRESETS] = { STR_km_physical, STR_km_auto, STR_km_ctrl_cmd, STR_km_alt_cmd };
        static const str_id kd[YR_KM_PRESETS] = { STR_km_physical_d, STR_km_auto_d, STR_km_ctrl_cmd_d, STR_km_alt_cmd_d };
        int p = A.keymap.preset < YR_KM_PRESETS ? A.keymap.preset : 0;
        kit_menu_separator(ui);
        for (int i = 0; i < YR_KM_PRESETS; i++)
            if (kit_menu_item(ui, S(kn[i]), .checked = i == p, .shortcut = S(kd[i]), .icon = i == 0 ? CUI_ICON_KEYBOARD : NULL) && i != p) {
                A.keymap.preset = (uint8_t)i;
                app_keymap_save();
            }
    }
}

/* the control center: its kinds at the left, the chosen kind's items at the right, Disconnect at the bottom (T3) */
static void control_center(cui_ctx *ui, int i, cui_rect anchor) {
    conn_ui *c = &A.conns[i];
    static int kind = CC_QUALITY;
    static const str_id kn[CC_COUNT] = { STR_cc_displays, STR_cc_quality, STR_cc_window, STR_cc_sound, STR_cc_security, STR_cc_tools };
    static const char *const ki[CC_COUNT] = { CUI_ICON_MONITOR, CUI_ICON_SPARKLES, CUI_ICON_MAXIMIZE_2, CUI_ICON_VOLUME_2, CUI_ICON_SHIELD, CUI_ICON_SETTINGS };
    kit_popover(ui, "cc", .anchor = anchor, .width = 520, .pad = 8, .max_height = 560) {
        cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_START) {
            cui_column(ui, .width = CUI_PX(150), .gap = 2) {
                for (int k = 0; k < CC_COUNT; k++) {
                    char id[16];
                    yb_snprintf(id, sizeof id, "cc-k%d", k);
                    if (kit_nav_item(ui, id, S(kn[k]), ki[k], k == kind)) kind = k;
                }
                cui_gap(ui, 8);
                static int test_cc;   /* (tests: YREMOTE_TEST_CC=N: that kind shown, for its screenshot) */
                if (getenv("YREMOTE_TEST_CC") && !test_cc++) kind = atoi(getenv("YREMOTE_TEST_CC"));
                if (kit_button(ui, "cc-disconnect", S(STR_disconnect), KIT_BUTTON_DANGER, true)) {
                    cui_popover_close(ui, "cc");
                    app_conn_close_later(i);
                }
            }
            cui_column(ui, .width = CUI_FILL, .gap = 2) {
                kit_text(ui, S(kn[kind]), .medium = true);
                cui_gap(ui, 4);
                if (!c->v || c->state != YR_VS_LIVE) kit_text(ui, state_text(c), .tone = KIT_TONE_MUTED);
                else if (kind == CC_DISPLAYS) cc_displays(ui, c);
                else if (kind == CC_QUALITY) cc_quality(ui, i);
                else if (kind == CC_WINDOW) {
                    if (kit_menu_item(ui, S(STR_fit), .checked = c->view.fit)) c->view.fit = true;
                    if (kit_menu_item(ui, S(STR_actual), .checked = !c->view.fit)) c->view.fit = false;
                    if (kit_menu_item(ui, S(STR_fullscreen), .checked = cui_app_is_fullscreen(A.app), .icon = CUI_ICON_MAXIMIZE_2))
                        cui_app_toggle_fullscreen(A.app);
                } else if (kind == CC_SOUND) {
                    bool on = c->volume > 0;
                    if (kit_menu_item(ui, S(STR_sound_on), .checked = on, .icon = CUI_ICON_VOLUME_2)) c->volume = on ? 0 : 1;
                    if (c->volume > 0) {
                        kit_text(ui, S(STR_volume), .tone = KIT_TONE_DIM, .small = true);
                        float vol = c->volume * 100;
                        cui_row(ui, .width = CUI_FILL, .pad_x = 10)
                            if (cui_slider_ex(ui, "volume", &vol, 0, 100, &(cui_slider_opts){ .step = 1, .width = CUI_FILL })) c->volume = vol / 100;
                    }
                } else if (kind == CC_SECURITY) security_items(ui, c);
                else cc_tools(ui, c);
            }
        }
    }
}

/* the strip over the picture: the tabs (one a computer's display), +, the state, the security card, the control center */
static void tabbar(cui_ctx *ui, conn_ui *c, const yr_viewer_stats *st, float w, bool immersive) {
    const kit_palette *p = kit_pal();
    bool keys_remote = c->view.focused;   /* (the keys go to the other computer: its shortcuts are not ours) */
    if (!keys_remote) {   /* ⌘1..9 a tab, ⌘W closes the one in front, ⌥⌘N the next display */
        int order[CONNS_MAX], n = 0;
        for (int i = 0; i < CONNS_MAX; i++) if (A.conns[i].used) order[n++] = i;
        for (int k = 0; k < n && k < 9; k++)
            if (cui_shortcut(ui, CUI_MOD_PRIMARY, (cui_key)(CUI_KEY_1 + k))) app_front_set(order[k]);
        if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_W)) app_conn_close_later(A.front);
        yr_display ds[YR_DISPLAYS_MAX];
        int cur = 0, nd = c->v && c->state == YR_VS_LIVE ? yr_viewer_displays(c->v, ds, YR_DISPLAYS_MAX, &cur) : 0;
        if (nd > 1 && cui_shortcut(ui, CUI_MOD_PRIMARY | CUI_MOD_ALT, CUI_KEY_N)) yr_viewer_display(c->v, (cur + 1) % nd);
    }
    cui_row(ui, .width = CUI_FILL, .height = CUI_PX(BAR_H), .align = CUI_ALIGN_CENTER, .pad_left = A.sidebar ? 8 : 8, .pad_right = 8, .gap = 2) {
        if (immersive) {   /* (fullscreen: the bar shows over the picture; the way out of it) */
            if (kit_icon_button(ui, CUI_ICON_MINIMIZE_2, S(STR_fullscreen))) cui_app_toggle_fullscreen(A.app);
        } else if (!A.sidebar) {
#ifdef __APPLE__
            cui_gap(ui, 68);   /* (the window's buttons, over this card while the sidebar is away) */
#endif
            if (kit_icon_button(ui, CUI_ICON_PANEL_LEFT, S(STR_show_sidebar))) A.sidebar = true;
        }
        {   /* the computer in front (and its display): the sidebar switches between them, no tabs here */
            char nm[160];
            tab_name(c, nm, sizeof nm);
            cui_gap(ui, 4);
            dot(ui, "bar-dot", c->state == YR_VS_LIVE ? 1 : 2);
            cui_box(ui, .max_width = w * 0.4f, .clip = true) kit_text(ui, nm, .medium = true, .nowrap = true);
            cui_gap(ui, 4);
        }
        /* +: the other displays of the one in front, each in a tab of its own, or another computer */
        kit_dropdown(ui, "tab-add", .icon = CUI_ICON_PLUS, .tip = S(STR_tab_add), .width = 280) {
            yr_display ds[YR_DISPLAYS_MAX];
            int cur = 0, nd = c->v && c->state == YR_VS_LIVE ? yr_viewer_displays(c->v, ds, YR_DISPLAYS_MAX, &cur) : 0;
            for (int d = 0; d < nd; d++) {
                if (d == cur) continue;
                char item[96];
                SF(item, sizeof item, STR_tab_add_display, KIT_TN("n", d + 1), KIT_TN("width", ds[d].w), KIT_TN("height", ds[d].h));
                if (kit_menu_item(ui, item, .icon = CUI_ICON_MONITOR)) app_conn_add_display(A.front, d);
            }
            if (nd > 1) kit_menu_separator(ui);
            if (kit_menu_item(ui, S(STR_tab_add_device), .icon = CUI_ICON_PLUS)) {
                A.page = PAGE_NEW;
                cui_request_component_focus(ui, cui_make_id(ui, "target"));
            }
        }
        static int test_add;   /* (tests: YREMOTE_TEST_ADD_DISPLAY=N: that display in a tab of its own once live) */
        if (getenv("YREMOTE_TEST_ADD_DISPLAY") && c->state == YR_VS_LIVE && ++test_add == 60)
            app_conn_add_display(A.front, atoi(getenv("YREMOTE_TEST_ADD_DISPLAY")) - 1);
        cui_canvas_result dr = cui_canvas(ui, "bar-drag", CUI_FILL, CUI_FILL, NULL, NULL, 0);   /* (the empty part moves the window) */
        if (dr.pressed) cui_app_drag_window(NULL);
        /* the state (T2): the signal, the time connected; its details on hover, a click puts them in the picture's corner */
        cui_row(ui, .align = CUI_ALIGN_CENTER, .gap = 6) {
            signal_paint sp = { signal_bars(st), tone(st->path == YR_PATH_P2P ? 1 : 2), kit_c(p->border) };
            if (c->state != YR_VS_LIVE) sp.on = kit_c(p->text_muted);
            cui_canvas_result sr = cui_canvas(ui, "signal", CUI_PX(18), CUI_PX(24), paint_signal, &sp, sizeof sp);
            char line[96] = "";
            if (c->state == YR_VS_LIVE && c->live_since > 0) {
                char d[32];
                kit_duration_text(d, sizeof d, (int)(cui_time(ui) - c->live_since));
                yb_snprintf(line, sizeof line, "%s · %d ms", d, st->rtt_ms > 0 ? st->rtt_ms : 0);
                cui_request_wakeup(ui, 1.0f);
            } else yb_snprintf(line, sizeof line, "%s", state_text(c));
            kit_text(ui, line, .tone = KIT_TONE_MUTED, .small = true, .nowrap = true);
            static int test_hover;   /* (tests: YREMOTE_TEST_DETAILS: the pointer rests on the signal, for its card's screenshot) */
            if (getenv("YREMOTE_TEST_DETAILS") && c->state == YR_VS_LIVE && ++test_hover > 40)
                cui_input_mouse_move(ui, sr.rect.x + sr.rect.w / 2, sr.rect.y + sr.rect.h / 2);
            if (c->state == YR_VS_LIVE) {
                if (sr.clicked) A.stats_corner = !A.stats_corner;
                detail_row rows[DETAIL_ROWS];
                int n = details(c, st, rows);
                kit_hover_card_rect(ui, "conn-details", sr.rect, 260) {
                    for (int k = 0; k < n; k++)
                        cui_row(ui, .width = CUI_FILL, .gap = 10) {
                            cui_box(ui, .width = CUI_FILL) kit_text(ui, rows[k].k, .tone = KIT_TONE_DIM, .small = true, .nowrap = true);
                            kit_text(ui, rows[k].v, .mono = true, .small = true, .nowrap = true);
                        }
                    cui_gap(ui, 4);
                    kit_text(ui, A.stats_corner ? S(STR_d_hint_off) : S(STR_d_hint_on), .tone = KIT_TONE_MUTED, .small = true);
                }
            }
        }
        /* the security card (T5): green when what that computer can do is on */
        if (c->state == YR_VS_LIVE && c->v) {
            yr_view_ask a;
            unsigned feat = 0;
            yr_viewer_ask_get(c->v, &a, &feat);
            bool ok = secure_now(&a, feat);
            cui_canvas_result sh = chip(ui, "sec-chip", ok ? S(STR_sec_ok) : S(STR_sec_attn), ok ? 1 : 2, 140);
            if (sh.clicked) cui_popover_toggle(ui, "sec-card");
            static int test_sec;   /* (tests: YREMOTE_TEST_SECURITY: the card open, for its screenshot) */
            if (getenv("YREMOTE_TEST_SECURITY") && test_sec++ == 40) cui_popover_open(ui, "sec-card");
            kit_popover(ui, "sec-card", .anchor = sh.rect, .width = 360, .pad = 12) {
                kit_text(ui, S(STR_cc_security), .medium = true);
                cui_gap(ui, 6);
                security_items(ui, c);
            }
        }
        /* the control center (T3): every function of the connection */
        cui_canvas_result ccr = { 0 };
        if (kit_icon_button(ui, CUI_ICON_MENU, S(STR_cc))) cui_popover_toggle(ui, "cc");
        ccr.rect = cui_last_rect(ui);
        static int test_cc_open;   /* (tests: YREMOTE_TEST_CC=N: the control center open on that kind) */
        if (getenv("YREMOTE_TEST_CC") && c->state == YR_VS_LIVE && test_cc_open++ == 50) cui_popover_open(ui, "cc");
        control_center(ui, A.front, ccr.rect);
        static int test_live;   /* (tests: YREMOTE_TEST_DISCONNECT: the control center's Disconnect a while after live) */
        if (getenv("YREMOTE_TEST_DISCONNECT") && c->state == YR_VS_LIVE && ++test_live == 60) app_conn_close_later(A.front);
    }
}

/* a card over the picture: a title, a line under it, a meter while something goes (pct < 0 none) */
static void over_card(cui_ctx *ui, const char *title, const char *sub, int pct, float k) {
    const kit_palette *p = kit_pal();
    cui_column(ui, .width = CUI_PX(300), .pad = 12, .gap = 6, .radius = 10, .bg = kit_c(p->popup_bg), .border = 1, .border_color = kit_c(p->border),
               .elevation = CUI_ELEVATION_FLOATING, .opacity = k > 0.01f ? k : 0.01f) {
        kit_text(ui, title, .medium = true, .nowrap = true);
        if (pct >= 0) {
            char id[16];
            yb_snprintf(id, sizeof id, "meter");
            kit_meter(ui, id, (float)pct / 100.0f, 276);
        }
        if (sub && sub[0]) kit_text(ui, sub, .tone = KIT_TONE_MUTED, .small = true, .fill = true);
    }
}

/* fullscreen (device-home.md "全屏"): the sidebar and the bar are away; the pointer at the top brings the bar over the
 * picture, resting EDGE_S at the left edge brings the sessions; a session chosen there, they go again */
#define EDGE_S 0.25
static bool edge_open, bar_open;
static void immersive_overlays(cui_ctx *ui, conn_ui *c, const yr_viewer_stats *st, float w) {
    const kit_palette *p = kit_pal();
    cui_vec2 m = cui_mouse_pos(ui);
    double now = cui_time(ui);
    static double edge_since;
    bool menus = cui_popover_is_open(ui, "cc") || cui_popover_is_open(ui, "sec-card");
    bar_open = (m.y >= 0 && m.y <= 3) || (bar_open && m.y < BAR_H + 12) || menus;
    if (m.x >= 0 && m.x <= 3 && m.y > BAR_H) {
        if (edge_since <= 0) edge_since = now;
        if (now - edge_since >= EDGE_S) edge_open = true;
        else cui_request_wakeup(ui, 0.05f);
    } else edge_since = 0;
    if (edge_open && m.x > SIDE_W + 24) edge_open = false;
    if (getenv("YREMOTE_TEST_EDGE")) edge_open = true;   /* (tests: the edge's sessions shown, for a screenshot) */
    if (getenv("YREMOTE_TEST_BAR")) bar_open = true;
    if (bar_open)
        cui_column(ui, .width = CUI_FILL, .height = CUI_FILL) {
            cui_column(ui, .width = CUI_FILL, .height = CUI_PX(BAR_H + 1), .bg = kit_c(p->editor_bg)) {
                tabbar(ui, c, st, w, true);
                kit_separator(ui);
            }
        }
    if (edge_open)
        cui_row(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 8, .pad_top = BAR_H + 8, .align = CUI_ALIGN_START) {
            cui_column(ui, .width = CUI_PX(SIDE_W), .height = CUI_FIT, .max_height = 2000, .pad = 8, .radius = KIT_RADIUS_ISLAND,
                       .bg = kit_c(p->sidebar_bg), .border = 1, .border_color = kit_c(p->popup_border), .elevation = CUI_ELEVATION_FLOATING) {
                bool home = nav_count(ui, "edge-home", S(STR_nav_all), CUI_ICON_LAYOUT_DASHBOARD, -1, false);
                if (session_rows(ui, "edge") || home) {
                    edge_open = false;
                    if (home) { A.page = PAGE_HOME; cui_app_toggle_fullscreen(A.app); }
                }
                cui_gap(ui, 6);
                kit_text(ui, S(STR_fs_edge), .tone = KIT_TONE_DIM, .small = true, .fill = true);
            }
        }
}

/* a demo session's picture (YREMOTE_DEMO): a desktop painted in its card's colors, fitted at 16:10 */
typedef struct { int look; char name[128]; } demo_paint;
static void paint_demo(cui_ctx *ui, cui_rect r, void *u) {
    const demo_paint *d = u;
    float pw = r.w, ph = pw * 10 / 16;
    if (ph > r.h) { ph = r.h; pw = ph * 16 / 10; }
    cui_rect pic = { r.x + (r.w - pw) / 2, r.y + (r.h - ph) / 2, pw, ph };
    paint_scene(ui, pic, d->look, 0);
    cui_draw_rect(ui, (cui_rect){ pic.x, pic.y, pic.w, 22 }, CUI_CORNERS(0), CUI_RGBA(0x10121a66));   /* (its menu bar) */
    cui_draw_text(ui, CUI_FONT_MEDIUM, 12, (cui_vec2){ pic.x + 12, kit_text_top(ui, CUI_FONT_MEDIUM, 12, pic.y, 22) }, CUI_RGBA(0xffffffe6), d->name, -1);
    cui_draw_text(ui, CUI_FONT_BODY, 12, (cui_vec2){ pic.x + pic.w - 48, kit_text_top(ui, CUI_FONT_BODY, 12, pic.y, 22) }, CUI_RGBA(0xffffffe6), "10:24", -1);
    /* two windows and a dock */
    for (int i = 0; i < 2; i++) {
        cui_rect wr = { pic.x + pic.w * (i ? 0.42f : 0.10f), pic.y + pic.h * (i ? 0.30f : 0.14f), pic.w * (i ? 0.46f : 0.40f), pic.h * (i ? 0.48f : 0.44f) };
        cui_draw_shadow(ui, wr, CUI_CORNERS(8), 18, 0, (cui_vec2){ 0, 6 }, CUI_RGBA(0x00000055));
        cui_draw_rect(ui, wr, CUI_CORNERS(8), CUI_RGBA(i ? 0x1e2129f2 : 0xf6f7f9f2));
        cui_draw_rect(ui, (cui_rect){ wr.x, wr.y, wr.w, 26 }, (cui_corners){ 8, 8, 0, 0 }, CUI_RGBA(i ? 0x2a2e38ff : 0xe6e8ecff));
        for (int k = 0; k < 3; k++)
            cui_draw_circle(ui, (cui_vec2){ wr.x + 14 + 14.0f * (float)k, wr.y + 13 }, 4.5f, CUI_RGBA(k == 0 ? 0xff5f57ff : k == 1 ? 0xfebc2eff : 0x28c840ff));
        for (int k = 0; k < 6; k++) {
            float lw = wr.w * (0.35f + 0.1f * (float)((k * 7 + i * 3) % 5));
            cui_draw_rect(ui, (cui_rect){ wr.x + 18, wr.y + 44 + 18.0f * (float)k, lw, 7 }, CUI_CORNERS(3.5f), CUI_RGBA(i ? 0x8a93a355 : 0x9aa2b055));
        }
    }
    float dw = pic.w * 0.36f;
    cui_rect dock = { pic.x + (pic.w - dw) / 2, pic.y + pic.h - 52, dw, 42 };
    cui_draw_rect(ui, dock, CUI_CORNERS(12), CUI_RGBA(0xffffff40));
    for (int k = 0; k < 7; k++) {
        float s = 28, x = dock.x + 10 + (dock.w - 20 - s) * (float)k / 6;
        cui_draw_rect(ui, (cui_rect){ x, dock.y + 7, s, s }, CUI_CORNERS(7), CUI_RGBA(LOOKS[k % 5].hill0));
    }
}

static void conn_page(cui_ctx *ui, float w, float h, bool immersive) {
    conn_ui *c = &A.conns[A.front];
    yr_viewer_stats st;
    conn_stats(c, &st);
    rates(c, &st);
    float sh = h;
    if (!immersive) {
        tabbar(ui, c, &st, w, false);
        kit_separator(ui);
        sh = h - BAR_H - 1;
    }
    c->view.dim = c->state != YR_VS_LIVE;
    c->view.ring = kit_c(kit_pal()->accent);
    /* the keyboard's hint: a while after the picture takes the keys */
    static bool was_focused;
    static double focus_t;
    double now = cui_time(ui);
    if (c->view.focused && !was_focused) focus_t = now;
    was_focused = c->view.focused;
    float hint_k = c->view.focused ? (float)(now < focus_t + HINT_S ? 1 : 1 - (now - focus_t - HINT_S) / 0.3) : 0;
    if (hint_k < 0) hint_k = 0;
    if (c->view.focused && hint_k > 0) cui_request_wakeup(ui, 0.05f);
    /* the file going (or just ended) */
    char fl[200];
    int pct;
    uv_mutex_lock(&A.prompt_lock);
    yb_snprintf(fl, sizeof fl, "%s", c->file_line);
    pct = c->file_pct;
    uv_mutex_unlock(&A.prompt_lock);
    if (strcmp(fl, c->file_seen)) { yb_snprintf(c->file_seen, sizeof c->file_seen, "%s", fl); c->file_t = now; }
    float file_k = fl[0] ? (pct >= 0 ? 1 : (float)(1 - (now - c->file_t - FILE_CARD_S) / 0.3)) : 0;
    if (file_k > 1) file_k = 1;
    if (file_k < 0) file_k = 0;
    if (file_k > 0 && pct < 0) cui_request_wakeup(ui, 0.1f);

    cui_box(ui, .dir = CUI_STACK, .width = CUI_FILL, .height = CUI_PX(sh), .bg = CUI_RGBA(STAGE_BG), .clip = true) {
        if (c->demo) {
            demo_paint dp;
            memset(&dp, 0, sizeof dp);
            dp.look = c->demo_look;
            yb_snprintf(dp.name, sizeof dp.name, "%s", c->name);
            cui_canvas(ui, "demo-pic", CUI_FILL, CUI_FILL, paint_demo, &dp, sizeof dp);
        } else yr_remote_view_build(ui, &c->view, w, sh);
        if (A.stats_corner && c->state == YR_VS_LIVE && c->view.last_rect.w > 0) {
            corner_paint cp;
            memset(&cp, 0, sizeof cp);
            cp.pic = c->view.last_rect;
            yr_viewer_stats st2;
            memset(&st2, 0, sizeof st2);
            if (c->v) yr_viewer_stats_get(c->v, &st2);
            cp.n = details(c, &st2, cp.rows);
            cui_paint_overlay(ui, paint_corner, &cp, sizeof cp);
            cui_request_wakeup(ui, 1.0f);   /* (its numbers change each second, a still picture too) */
        }
        if (c->state != YR_VS_LIVE) {   /* (connecting, asking, reconnecting, ended: a card over the last picture) */
            cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
                const char *sub = c->state == YR_VS_CONNECTING ? (c->was_live ? S(STR_reconnect_body) : S(STR_connecting_body)) : why_text(c->why);
                over_card(ui, state_text(c), sub, -1, 1);
                if (c->state == YR_VS_CLOSED || c->state == YR_VS_REFUSED) {
                    cui_gap(ui, 10);
                    cui_row(ui, .gap = 8) {
                        if (kit_button(ui, "again", S(STR_try_again), KIT_BUTTON_PRIMARY, true)) {
                            yb_snprintf(A.target, sizeof A.target, "%s", c->target);
                            app_conn_close_later(A.front);
                            A.page = PAGE_NEW;
                            cui_request_component_focus(ui, cui_make_id(ui, "secret"));
                        }
                    }
                }
            }
        }
        if (hint_k > 0) {
            cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_END, .pad_bottom = 14) {
#ifdef __APPLE__
                const char *keys = "⌃⌥⌘";
#else
                const char *keys = "Ctrl+Alt+Win";
#endif
                char t[200];
                char nm[128];
                uv_mutex_lock(&A.prompt_lock);
                yb_snprintf(nm, sizeof nm, "%s", c->name);
                uv_mutex_unlock(&A.prompt_lock);
                SF(t, sizeof t, STR_keys_remote, KIT_TS("name", nm), KIT_TS("keys", keys));
                cui_row(ui, .pad_x = 12, .pad_y = 6, .radius = 14, .bg = CUI_RGBA(0x16181dd8), .opacity = hint_k)
                    cui_text(ui, t, .color = CUI_RGBA(0xe6e8ecff), .size = KIT_FONT_SMALL);
            }
        }
        if (file_k > 0) {
            cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_END, .justify = CUI_JUSTIFY_END, .pad = 14)
                over_card(ui, fl, NULL, pct, file_k);
        }
        if (immersive) immersive_overlays(ui, c, &st, w);
    }
    /* files dropped on the page: sent to this computer (transport.md: the files channel, behind the picture) */
    for (int i = 0; c->v && i < cui_dropped_file_count(ui); i++) yr_viewer_send_file(c->v, cui_dropped_file(ui, i));
}

/* ---- this computer's page ---- */

/* a setting's state at its right: good (1, the added color), a problem (2, the warning's), or plain (0, dim) */
static void status(cui_ctx *ui, const char *text, int t) {
    kit_text(ui, text, .tone = t == 1 ? KIT_TONE_ADDED : t == 2 ? KIT_TONE_WARNING : KIT_TONE_DIM, .nowrap = true);
}

/* the background service's buttons (main.c admin_work): one run as an administrator at a time */
static bool admin_busy(void) {
    uv_mutex_lock(&A.prompt_lock);
    bool b = A.W.admin_running || A.W.admin_want;
    uv_mutex_unlock(&A.prompt_lock);
    return b;
}

/* what to say of the last run for these jobs (mask): waiting, done, refused, failed; NULL nothing */
static const char *admin_text(unsigned mask, char *buf, size_t cap) {
    uv_mutex_lock(&A.prompt_lock);
    int run = A.W.admin_running, last = A.W.admin_last, end = A.W.admin_end;
    unsigned want = A.W.admin_want;
    char err[200];
    yb_snprintf(err, sizeof err, "%s", A.W.admin_err);
    uv_mutex_unlock(&A.prompt_lock);
    if ((unsigned)run & mask || want & mask) return S(STR_svc_working);
    if (!((unsigned)last & mask) || end < 0) return NULL;
    if (end == 1) return S(STR_svc_canceled);
    if (end == 2) {
        if (err[0] == '#') SF(buf, cap, STR_svc_failed_code, KIT_TN("code", atoi(err + 1)));
        else SF(buf, cap, STR_svc_failed, KIT_TS("why", err));
        return buf;
    }
    return last == ADMIN_INSTALL ? S(STR_svc_done_install) : last == ADMIN_UNINSTALL ? S(STR_svc_done_uninstall) : S(STR_svc_synced);
}

/* under a section whose setting goes to the service too: what the last run for it did, else that it will ask */
static void admin_note(cui_ctx *ui, unsigned job) {
    char buf[300];
    const char *t = admin_text(job, buf, sizeof buf);
    if (t) kit_section_note(ui, t);
    else if (A.by_service) kit_section_note(ui, S(STR_svc_admin_note));
}

/* macOS: run from where Gatekeeper put it (App Translocation) or from the disk image: a service there would point at a
 * path that goes away */
static bool app_runs_from_temp(void) {
#ifdef __APPLE__
    static int known = -1;
    if (known < 0) {
        char self[1024];
        known = yr_self_path(self, sizeof self) && (strstr(self, "/AppTranslocation/") || !strncmp(self, "/Volumes/YRemote", 16));
    }
    return known == 1;
#else
    return false;
#endif
}

#ifdef __APPLE__
static void open_privacy(const char *pane) {
    char url[160];
    yb_snprintf(url, sizeof url, "x-apple.systempreferences:com.apple.preference.security?%s", pane);
    cui_app_open_url(url);
}
#endif

/* a one-time code as the platform makes it (its "用码添加"): 12 of 23456789ABCDEFGHJKMNPQRSTUVWXYZ, case, spaces and
 * dashes forgiven, into "XXXX-XXXX-XXXX"; false when it is not one */
static bool claim_code(const char *in, char out[15]) {
    static const char alpha[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
    int n = 0;
    for (const char *p = in; *p; p++) {
        char c = *p >= 'a' && *p <= 'z' ? (char)(*p - 32) : *p;
        if (c == ' ' || c == '-' || c == '\t') continue;
        if (n == 12 || !strchr(alpha, c)) return false;
        out[n + n / 4] = c;
        if (n % 4 == 3 && n < 11) out[n + n / 4 + 1] = '-';
        n++;
    }
    out[14] = 0;
    return n == 12;
}

/* logging in to the platform's account (not logged in yet): the browser, a one-time code from the platform's page (the
 * usual way for a computer far away: made there, typed here), or the account's password. One card, a tab each */
enum { LOGIN_LINK = 0, LOGIN_CODE, LOGIN_PW };
static void login_card(cui_ctx *ui, bool busy, bool linking, const char *lerr, const char *lurl, const char *lcode,
                       char *user, size_t user_cap, char *pass, size_t pass_cap) {
    static int how = LOGIN_LINK;
    static char claim[40];
    static int test_how = -1;   /* (tests: YREMOTE_TEST_LOGIN=link|code|pw: that tab shown) */
    if (test_how < 0) {
        const char *t = getenv("YREMOTE_TEST_LOGIN");
        test_how = t && !strcmp(t, "code") ? LOGIN_CODE : t && !strcmp(t, "pw") ? LOGIN_PW : LOGIN_LINK;
        how = test_how;
    }
    cui_column(ui, .width = CUI_FILL, .pad = 14, .gap = 12) {
        cui_column(ui, .width = CUI_FILL, .gap = 2) {
            kit_text(ui, S(STR_login_label), .medium = true);
            kit_text(ui, S(STR_login_desc), .tone = KIT_TONE_MUTED, .small = true, .fill = true);
        }
        const char *labels[3] = { S(STR_login_how_link), S(STR_login_how_code), S(STR_pw_login) };
        kit_segmented(ui, "login-how", labels, 3, &how);
        /* what is going on: waiting for the browser, logging in, why it failed; else this tab's own words */
        char wait[160];
        SF(wait, sizeof wait, STR_link_waiting, KIT_TS("code", lcode));
        const char *line = lcode[0] && how == LOGIN_LINK ? wait : busy ? S(STR_logging_in) : NULL;
        int tone = KIT_TONE_MUTED;
        if (!line && lerr[0]) { line = lerr; tone = KIT_TONE_ERROR; }
        if (how == LOGIN_LINK) {
            kit_text(ui, S(STR_login_link_d), .tone = KIT_TONE_MUTED, .small = true, .fill = true);
            cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER) {
                if (!lcode[0] && kit_button(ui, "link-go", S(STR_link_login), KIT_BUTTON_PRIMARY, !linking && !busy)) app_link_login();
                if (lurl[0] && kit_button(ui, "link-again", S(STR_link_open_again), KIT_BUTTON_NEUTRAL, true)) cui_app_open_url(lurl);
            }
        } else if (how == LOGIN_CODE) {
            kit_text(ui, S(STR_login_code_d), .tone = KIT_TONE_MUTED, .small = true, .fill = true);
            char code[15];
            bool valid = claim_code(claim, code);
            int go = 0;
            cui_row(ui, .width = CUI_FILL, .max_width = 460, .gap = 8, .align = CUI_ALIGN_CENTER) {
                cui_box(ui, .width = CUI_FILL)
                    go = kit_input(ui, "claim", claim, sizeof claim, .placeholder = "XXXX-XXXX-XXXX", .framed = true, .height = 34);
                if (kit_button(ui, "claim-go", S(STR_login_code_go), KIT_BUTTON_PRIMARY, valid && !busy)) go |= CUI_SUBMITTED;
            }
            if ((go & CUI_SUBMITTED) && valid && !busy) {   /* (account_login as "#claim": the code is its password, once) */
                app_login("#claim", code);
                memset(claim, 0, sizeof claim);
            }
            if (!line && claim[0] && !valid) { line = S(STR_login_code_bad); tone = KIT_TONE_WARNING; }
        } else {
            int go = 0;
            cui_column(ui, .width = CUI_FILL, .max_width = 460, .gap = 8) {
                go |= kit_input(ui, "login-user", user, user_cap, .placeholder = S(STR_login_field), .framed = true, .height = 34);
                go |= kit_input(ui, "login-pass", pass, pass_cap, .placeholder = S(STR_password_field), .framed = true, .height = 34, .password = true);
                cui_row(ui, .width = CUI_FILL, .justify = CUI_JUSTIFY_END)
                    if (kit_button(ui, "login-go", S(STR_login), KIT_BUTTON_PRIMARY, user[0] && pass[0] && !busy)) go |= CUI_SUBMITTED;
            }
            if ((go & CUI_SUBMITTED) && user[0] && pass[0] && !busy) { app_login(user, pass); memset(pass, 0, pass_cap); }
        }
        if (line) kit_text(ui, line, .tone = tone, .small = true, .fill = true);
    }
}

static void me_page(cui_ctx *ui) {
    double now = cui_time(ui);
    if (now - A.perms_t > 2 || A.perms_t == 0) {   /* (the system asked every 2 s while shown: cheap, not each frame) */
        A.perms_t = now;
        A.screen_ok = yr_capture_allowed(false);
        A.inject_ok = yr_inject_allowed(false);
    }
    cui_request_wakeup(ui, 2.0f);
    cui_scroll(ui, .id = "me-scroll", .width = CUI_FILL, .height = CUI_FILL) {
        cui_column(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .pad_x = 24, .pad_top = 40, .pad_bottom = 32) {
            cui_column(ui, .width = CUI_FILL, .max_width = PAGE_W, .gap = 16) {
                cui_column(ui, .width = CUI_FILL, .gap = 4) {
                    kit_title(ui, S(STR_this_computer));
                    kit_text(ui, S(STR_me_sub), .tone = KIT_TONE_MUTED, .fill = true);
                }
                uv_mutex_lock(&A.prompt_lock);
                int n = A.viewers;
                char fl[200];
                yb_snprintf(fl, sizeof fl, "%s", A.host_file);
                uv_mutex_unlock(&A.prompt_lock);
                kit_section(ui, S(STR_sec_now)) {
                    if (!n) kit_setting_empty(ui, S(STR_no_viewers_row));
                    else {
                        char line[96];
                        SF(line, sizeof line, STR_viewers_n, KIT_TN("n", n));
                        kit_setting_begin_ex(ui, "viewers", line, &(kit_setting_opts){ .description = fl[0] ? fl : S(STR_file_from_here) });
                        if (kit_button(ui, "drop-all", S(STR_disconnect_all), KIT_BUTTON_DANGER, A.hosting)) {
                            app_hosting_set(false);
                            app_hosting_set(true);
                        }
                        kit_setting_end(ui);
                    }
                }
                kit_section(ui, S(STR_sec_platform)) {   /* (plans/08 Y1) */
                    uv_mutex_lock(&A.prompt_lock);
                    bool fetching = A.W.fetching || A.W.fetch;
                    char ferr[200];
                    yb_snprintf(ferr, sizeof ferr, "%s", A.W.fetch_err);
                    uint64_t pnum = A.W.number;
                    uv_mutex_unlock(&A.prompt_lock);
                    if (A.plat_name[0]) {
                        char desc[300];
                        char nt[32] = "";
                        if (pnum) number_text(pnum, nt, sizeof nt);
                        yb_snprintf(desc, sizeof desc, "%s%s%s", S(STR_plat_desc), nt[0] ? " · " : "", nt);
                        kit_setting_begin_ex(ui, "plat", A.plat_name, &(kit_setting_opts){ .description = desc });
                        if (kit_button(ui, "plat-remove", S(STR_remove), KIT_BUTTON_GHOST, !admin_busy())) app_platform_clear();
                        kit_setting_end(ui);
                    } else {
                        static char addr[256];
                        kit_setting_begin_ex(ui, "plat", S(STR_plat_label), &(kit_setting_opts){ .description = fetching ? S(STR_fetching) : ferr[0] ? ferr : S(STR_plat_desc) });
                        cui_box(ui, .width = CUI_PX(220)) {
                            int r = kit_input(ui, "plat-addr", addr, sizeof addr, .placeholder = S(STR_plat_addr_field), .framed = true);
                            if ((r & CUI_SUBMITTED) && addr[0] && !fetching) app_platform_fetch(addr);
                        }
                        if (kit_button(ui, "plat-use", S(STR_use), KIT_BUTTON_PRIMARY, addr[0] && !fetching)) app_platform_fetch(addr);
                        kit_setting_end(ui);
                    }
                    admin_note(ui, ADMIN_PLATFORM);
                }
                if (A.platform) kit_section(ui, S(STR_sec_account)) {   /* (plans/08 Y3) */
                    uv_mutex_lock(&A.prompt_lock);
                    uint64_t acct = A.W.acct, owner = A.W.account;
                    bool busy = A.W.logging_in;
                    char lerr[200], lname[128];
                    yb_snprintf(lerr, sizeof lerr, "%s", A.W.login_err);
                    yb_snprintf(lname, sizeof lname, "%s", A.W.acct_login);
                    uv_mutex_unlock(&A.prompt_lock);
                    static char user[128], pass[128];
                    if (acct) {
                        char who[200], fallback[64];
                        { char an[24]; yb_snprintf(an, sizeof an, "%llu", (unsigned long long)acct); SF(fallback, sizeof fallback, STR_account_n, KIT_TS("account", an)); }
                        SF(who, sizeof who, STR_logged_in_as, KIT_TS("who", lname[0] ? lname : fallback));
                        bool here = (A.by_service || (A.hosting && A.plat_has_cred));
                        kit_setting_begin_ex(ui, "acct", who, &(kit_setting_opts){ .description = !here ? NULL : owner == acct ? S(STR_this_in_account) : S(STR_this_not_in_account) });
                        if (kit_button(ui, "logout", S(STR_logout), KIT_BUTTON_GHOST, true)) app_logout();
                        kit_setting_end(ui);
                    }
                    uv_mutex_lock(&A.prompt_lock);
                    bool linking = A.W.linking;
                    char lurl[300], lcode[16];
                    yb_snprintf(lurl, sizeof lurl, "%s", A.W.link_url);
                    yb_snprintf(lcode, sizeof lcode, "%s", A.W.link_code);
                    uv_mutex_unlock(&A.prompt_lock);
                    if (!acct) login_card(ui, busy, linking, lerr, lurl, lcode, user, sizeof user, pass, sizeof pass);
                }
                kit_section(ui, S(STR_sec_accept)) {
                    if (A.by_service) kit_section_note(ui, S(STR_by_service));
                    else {
                        kit_setting_begin_ex(ui, "hosting", S(STR_hosting), &(kit_setting_opts){ .description = A.host_err[0] ? A.host_err : S(STR_hosting_desc) });
                        if (kit_switch(ui, "hosting-sw", A.hosting)) app_hosting_set(!A.hosting);
                        kit_setting_end(ui);
                    }
                    if (A.hosting) {
                        char addr[96];
                        yb_snprintf(addr, sizeof addr, "%s:%d", A.ip[0] ? A.ip : "127.0.0.1", YR_DIRECT_PORT);
                        kit_setting_begin_ex(ui, "address", A.plat_has_cred ? S(STR_direct_label) : S(STR_address), &(kit_setting_opts){ .description = S(STR_address_desc) });
                        kit_text(ui, addr, .mono = true, .nowrap = true);
                        kit_copy_button(ui, "copy-addr2", addr);
                        kit_setting_end(ui);
                        kit_setting_begin_ex(ui, "key", S(STR_key), &(kit_setting_opts){ .description = S(STR_key_desc) });
                        key_text(ui, "me-key2", A.key, 13);
                        kit_copy_button(ui, "copy-key2", A.key);
                        if (kit_icon_button(ui, CUI_ICON_REFRESH_CW, S(STR_new_key))) app_key_renew();
                        kit_setting_end(ui);
                    }
                }
                kit_section(ui, S(STR_sec_unattended)) {
                    kit_setting_begin_ex(ui, "pw", S(STR_access_pw), &(kit_setting_opts){ .description = A.pw_short ? S(STR_pw_short) : S(STR_pw_desc) });
                    if (A.pw_editing) {
                        cui_box(ui, .width = CUI_PX(180)) {
                            int r = kit_input(ui, "new-pw", A.new_pw, sizeof A.new_pw, .placeholder = S(STR_pw_short), .framed = true, .password = true,
                                              .autofocus = true);
                            if (r & CUI_SUBMITTED) {
                                app_password_set(A.new_pw);
                                if (!A.pw_short) { memset(A.new_pw, 0, sizeof A.new_pw); A.pw_editing = false; }
                            }
                        }
                        if (kit_button(ui, "pw-cancel", S(STR_cancel), KIT_BUTTON_GHOST, true)) {
                            memset(A.new_pw, 0, sizeof A.new_pw);
                            A.pw_editing = A.pw_short = false;
                        }
                        if (kit_button(ui, "pw-set", S(STR_set), KIT_BUTTON_PRIMARY, A.new_pw[0] != 0)) {
                            app_password_set(A.new_pw);
                            if (!A.pw_short) { memset(A.new_pw, 0, sizeof A.new_pw); A.pw_editing = false; }
                        }
                    } else {
                        status(ui, A.has_pw ? S(STR_pw_is_set) : S(STR_pw_none), A.has_pw ? 1 : 0);
                        if (kit_button(ui, "pw-change", A.has_pw ? S(STR_change) : S(STR_set), KIT_BUTTON_NEUTRAL, true)) A.pw_editing = true;
                        if (A.has_pw && kit_button(ui, "pw-clear", S(STR_clear), KIT_BUTTON_GHOST, true)) app_password_clear();
                    }
                    kit_setting_end(ui);
                    admin_note(ui, ADMIN_PASSWORD);
                    {
                        char sd[300];
                        const char *desc = admin_text(ADMIN_INSTALL | ADMIN_UNINSTALL, sd, sizeof sd);
                        bool moved = app_runs_from_temp();
                        kit_setting_begin_ex(ui, "svc", S(STR_service), &(kit_setting_opts){ .description = desc ? desc : moved ? S(STR_svc_move_first) : S(STR_service_desc) });
                        status(ui, A.by_service ? S(STR_installed) : S(STR_not_installed), A.by_service ? 1 : 0);
                        if (A.by_service) {
                            if (kit_button(ui, "svc-uninstall", S(STR_svc_uninstall), KIT_BUTTON_GHOST, !admin_busy())) app_admin(ADMIN_UNINSTALL);
                        } else if (kit_button(ui, "svc-install", S(STR_svc_install), KIT_BUTTON_PRIMARY, !admin_busy() && !moved))
                            app_admin(ADMIN_INSTALL);
                        kit_setting_end(ui);
                    }
                }
                kit_section(ui, S(STR_sec_keys)) {   /* (the key mapping: a preset, then the person's own keys first) */
                    static const str_id kn[YR_KM_PRESETS] = { STR_km_physical, STR_km_auto, STR_km_ctrl_cmd, STR_km_alt_cmd };
                    int p = A.keymap.preset < YR_KM_PRESETS ? A.keymap.preset : 0;
                    kit_setting_begin_ex(ui, "km-preset", S(STR_km_preset), &(kit_setting_opts){ .description = S(STR_km_preset_desc) });
                    cui_box(ui, .width = CUI_PX(200)) kit_select_field(ui, "km-preset-f", S(kn[p])) {
                        for (int i = 0; i < YR_KM_PRESETS; i++)
                            if (kit_menu_item(ui, S(kn[i]), .checked = i == p) && i != p) { A.keymap.preset = (uint8_t)i; app_keymap_save(); }
                    }
                    kit_setting_end(ui);
#ifdef __APPLE__
                    const bool mac = true;
#else
                    const bool mac = false;
#endif
                    int del = -1;
                    for (int i = 0; i < A.keymap.n; i++) {
                        char a[48], b[48], row[120], id[24];
                        yr_hid_name(A.keymap.from[i], mac, a, sizeof a);
                        yr_hid_name(A.keymap.to[i], mac, b, sizeof b);
                        yb_snprintf(row, sizeof row, "%s  →  %s", a, b);
                        yb_snprintf(id, sizeof id, "km-%d", i);
                        kit_setting_begin_ex(ui, id, row, &(kit_setting_opts){ 0 });
                        yb_snprintf(id, sizeof id, "km-x-%d", i);
                        if (kit_button(ui, id, S(STR_remove), KIT_BUTTON_GHOST, true)) del = i;
                        kit_setting_end(ui);
                    }
                    if (del >= 0) { yr_keymap_remove(&A.keymap, del); app_keymap_save(); }
                    if (!A.keymap.n && !A.km_capture) kit_setting_empty(ui, S(STR_km_none));
                    char wait[160] = "";
                    if (A.km_capture == 2) {
                        char a[48];
                        yr_hid_name(A.km_from, mac, a, sizeof a);
                        SF(wait, sizeof wait, STR_km_wait_to, KIT_TS("key", a));
                    }
                    kit_setting_begin_ex(ui, "km-add", S(STR_km_add_label), &(kit_setting_opts){
                        .description = A.km_capture == 1 ? S(STR_km_wait_from) : A.km_capture == 2 ? wait : S(STR_km_add_desc) });
                    if (A.km_capture) {
                        if (kit_button(ui, "km-cancel", S(STR_cancel), KIT_BUTTON_GHOST, true)) A.km_capture = 0;
                    } else if (kit_button(ui, "km-rec", S(STR_km_add), KIT_BUTTON_NEUTRAL, A.keymap.n < YR_KEYMAP_MAX)) A.km_capture = 1;
                    kit_setting_end(ui);
#ifdef _WIN32
                    kit_section_note(ui, S(STR_km_sys_win));
#elif defined(__APPLE__)
                    kit_section_note(ui, A.keygrab ? S(STR_km_sys_mac) : S(STR_km_sys_no));
#endif
                }
                kit_section(ui, S(STR_sec_local)) {   /* (device-home.md "本地保存" 4: the records and the credentials apart) */
                    static int confirm;   /* 1 the records, 2 the credentials: its dialog open */
                    kit_setting_begin_ex(ui, "local-clear", S(STR_local_clear), &(kit_setting_opts){ .description = S(STR_local_clear_d) });
                    if (kit_button(ui, "local-clear-go", S(STR_clear), KIT_BUTTON_NEUTRAL, A.recent.n || A.cards.n)) confirm = 1;
                    kit_setting_end(ui);
                    kit_setting_begin_ex(ui, "creds-clear", S(STR_creds_clear), &(kit_setting_opts){ .description = S(STR_creds_clear_d) });
                    if (kit_button(ui, "creds-clear-go", S(STR_clear), KIT_BUTTON_NEUTRAL, true)) confirm = 2;
                    kit_setting_end(ui);
                    if (confirm) {
                        bool open = true, go = false;
                        kit_dialog(ui, S(confirm == 1 ? STR_local_clear : STR_creds_clear), &open, .width = 380,
                                   .description = S(confirm == 1 ? STR_local_clear_d : STR_creds_clear_d)) {
                            kit_dialog_footer(ui) {
                                cui_box(ui, .width = CUI_FILL) {}
                                if (kit_button(ui, "clear-no", S(STR_cancel), KIT_BUTTON_GHOST, true)) open = false;
                                if (kit_button(ui, "clear-yes", S(STR_confirm_clear), KIT_BUTTON_DANGER, true)) go = true;
                            }
                        }
                        if (go && confirm == 1) { app_local_clear(); kit_toast(ui, S(STR_local_cleared), 1); }
                        if (go && confirm == 2) {
                            char t[64];
                            SF(t, sizeof t, STR_creds_cleared, KIT_TN("n", app_credentials_clear()));
                            kit_toast(ui, t, 1);
                        }
                        if (go || !open) confirm = 0;
                    }
                }
                kit_section(ui, S(STR_sec_trusted)) {   /* (plans/08 Y5: those let in without asking) */
                    uv_mutex_lock(&A.prompt_lock);
                    int nt = A.ntrusted;
                    yr_trust tl[TRUST_MAX];
                    memcpy(tl, A.trusted, (size_t)nt * sizeof tl[0]);
                    uv_mutex_unlock(&A.prompt_lock);
                    if (!nt) kit_setting_empty(ui, S(STR_no_trusted));
                    int forget = -1;
                    for (int i = 0; i < nt; i++) {   /* (at most TRUST_MAX) */
                        char id[24], when[32] = "", desc[200];
                        yb_snprintf(id, sizeof id, "trust-%d", i);
                        when_text(tl[i].at, when, sizeof when);
                        yb_snprintf(desc, sizeof desc, "%s%s%s", tl[i].peer, when[0] ? " · " : "", when);
                        kit_setting_begin_ex(ui, id, tl[i].name[0] ? tl[i].name : tl[i].peer, &(kit_setting_opts){ .description = desc });
                        yb_snprintf(id, sizeof id, "trust-x-%d", i);
                        if (kit_button(ui, id, S(STR_forget_trust), KIT_BUTTON_GHOST, true)) forget = i;
                        kit_setting_end(ui);
                    }
                    if (forget >= 0) app_trust_forget(forget);
                    if (nt) kit_section_note(ui, S(STR_trusted_desc));
                }
#ifdef __APPLE__
                kit_section(ui, S(STR_sec_perms)) {
                    kit_setting_begin_ex(ui, "perm-screen", S(STR_perm_screen), &(kit_setting_opts){ .description = S(STR_perm_screen_desc) });
                    status(ui, A.screen_ok ? S(STR_allowed) : S(STR_not_allowed), A.screen_ok ? 1 : 2);
                    if (!A.screen_ok && kit_button(ui, "perm-screen-go", S(STR_open_settings), KIT_BUTTON_NEUTRAL, true)) {
                        if (!yr_capture_allowed(true)) open_privacy("Privacy_ScreenCapture");
                    }
                    kit_setting_end(ui);
                    kit_setting_begin_ex(ui, "perm-ax", S(STR_perm_ax), &(kit_setting_opts){ .description = S(STR_perm_ax_desc) });
                    status(ui, A.inject_ok ? S(STR_allowed) : S(STR_not_allowed), A.inject_ok ? 1 : 2);
                    if (!A.inject_ok && kit_button(ui, "perm-ax-go", S(STR_open_settings), KIT_BUTTON_NEUTRAL, true)) {
                        if (!yr_inject_allowed(true)) open_privacy("Privacy_Accessibility");
                    }
                    kit_setting_end(ui);
                }
#endif
            }
        }
    }
    for (int i = 0; A.host && i < cui_dropped_file_count(ui); i++) yr_host_send_file(A.host, cui_dropped_file(ui, i));
}

/* ---- a viewer asking (host_decide waits for this) ---- */

static void prompt(cui_ctx *ui) {
    uv_mutex_lock(&A.prompt_lock);
    bool open = A.prompt_open && !A.prompt_done;
    char who[160];
    yb_snprintf(who, sizeof who, "%s", A.prompt_who);
    uv_mutex_unlock(&A.prompt_lock);
    if (!open) { A.ask_shown = false; return; }
    double now = cui_time(ui);
    if (!A.ask_shown) {   /* (decisions A3: see, control and sound ticked; the clipboard and files only when ticked here) */
        A.ask_shown = true;
        A.ask_since = now;
        A.ask_perms = YR_PERM_VIEW | YR_PERM_CONTROL | YR_PERM_AUDIO;
        A.ask_trust = false;
    }
    int left = PROMPT_S - (int)(now - A.ask_since);
    if (left < 0) left = 0;
    cui_request_wakeup(ui, 0.5f);
    bool show = true;
    static const struct { unsigned bit; str_id label; } boxes[] = {
        { YR_PERM_CONTROL, STR_perm_control }, { YR_PERM_CLIP, STR_perm_clip }, { YR_PERM_FILE, STR_perm_file }, { YR_PERM_AUDIO, STR_perm_audio },
    };
    int answered = 0;   /* 1 allowed, 2 refused */
    kit_dialog(ui, S(STR_ask_title), &show, .width = 420, .description = who) {
        cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER) {
            icon(ui, "ask-eye", CUI_ICON_EYE);
            kit_text(ui, S(STR_perm_view), .medium = true);
            kit_text(ui, S(STR_perm_view_note), .tone = KIT_TONE_DIM, .small = true);
        }
        for (size_t i = 0; i < sizeof boxes / sizeof boxes[0]; i++) {
            bool on = (A.ask_perms & boxes[i].bit) != 0;
            char id[16];
            yb_snprintf(id, sizeof id, "ask-%u", boxes[i].bit);
            if (kit_checkbox(ui, id, S(boxes[i].label), &on)) A.ask_perms = on ? A.ask_perms | boxes[i].bit : A.ask_perms & ~boxes[i].bit;
        }
        uv_mutex_lock(&A.prompt_lock);
        bool can_trust = A.prompt_peer[0] != 0;
        uv_mutex_unlock(&A.prompt_lock);
        if (can_trust) { cui_gap(ui, 4); kit_checkbox(ui, "ask-trust", S(STR_ask_trust), &A.ask_trust); }
        kit_dialog_footer(ui) {
            char cd[64];
            SF(cd, sizeof cd, STR_ask_countdown, KIT_TN("seconds", left));
            cui_box(ui, .width = CUI_FILL) kit_text(ui, cd, .tone = KIT_TONE_DIM, .small = true);
            /* YKit's buttons that show the key answering the same (ycode's request card's): Esc refuses (the dialog's own
             * close), Return allows */
            if (kit_key_button(ui, "ask-refuse", S(STR_refuse), "Esc", false)) answered = 2;
            if (kit_key_button(ui, "ask-allow", S(STR_allow_sel), "\xe2\x86\xb5", true)) answered = 1;
        }
    }
    if (show && !answered && !cui_wants_keyboard(ui) && cui_key_pressed(ui, CUI_KEY_ENTER)) answered = 1;
    if (!show && !answered) answered = 2;   /* (Esc, or a click outside: refused) */
    if (answered) app_ask_answer(answered == 1 ? (A.ask_perms | YR_PERM_VIEW) : 0);
}

/* ---- the whole window ---- */

static void recent_note(void) {   /* (a connection first live: into the recent list, saved) */
    for (int i = 0; i < CONNS_MAX; i++) {
        conn_ui *c = &A.conns[i];
        if (!c->used || c->in_recent || c->state != YR_VS_LIVE) continue;
        c->in_recent = true;
        yr_viewer_stats st;
        memset(&st, 0, sizeof st);
        if (c->v) yr_viewer_stats_get(c->v, &st);
        char name[128];
        uv_mutex_lock(&A.prompt_lock);
        yb_snprintf(name, sizeof name, "%s", c->name);
        uv_mutex_unlock(&A.prompt_lock);
        yr_recent_touch(&A.recent, name, c->target, (int64_t)time(NULL), st.path);
        app_recent_save();
        if (!c->demo) app_saved_note(c);
        if (c->save_key[0]) {   /* (the form's box: kept by the system only now that the key proved right) */
            app_secret_put(c->target, c->save_key);
            memset(c->save_key, 0, sizeof c->save_key);
        }
        int ci = yr_cards_find(&A.cards, c->target);
        if (c->save_card && (ci < 0 || !A.cards.e[ci].pinned)) yr_cards_add(&A.cards, c->target, name, (int64_t)time(NULL));
        else if (ci >= 0 && strcmp(name, c->target)) yb_snprintf(A.cards.e[ci].name, sizeof A.cards.e[ci].name, "%s", name);   /* (the name it says now) */
        if (c->save_card || ci >= 0) app_cards_save();
        c->save_card = false;
    }
}

/* while this computer is controlled (plans/11 T6, security.md "被控时一直有标志"): a band over the window, how many, and
 * Disconnect all; open, each one: who, what it may do, what it asked of this computer, for how long, its own Disconnect.
 * Its height (0 none) */
#define BANNER_H 34.0f
static float banner(cui_ctx *ui, float w) {
    uv_mutex_lock(&A.prompt_lock);
    int n = A.viewers;
    uv_mutex_unlock(&A.prompt_lock);
    static yr_host_viewer vs[8];
    int nv = A.host ? yr_host_viewers(A.host, vs, 8) : 0;
    if (A.host) n = nv;
    if (n <= 0) return 0;
    static bool open;
    static bool test_open;   /* (tests: YREMOTE_TEST_BANNER: the list open, for its screenshot) */
    if (getenv("YREMOTE_TEST_BANNER") && !test_open) open = test_open = true;
    const kit_palette *p = kit_pal();
    float hh = BANNER_H + (open ? (float)nv * 30 + 6 : 0);
    cui_column(ui, .width = CUI_PX(w), .height = CUI_PX(hh), .bg = kit_c(p->warning), .pad_x = 12) {
        cui_row(ui, .width = CUI_FILL, .height = CUI_PX(BANNER_H), .align = CUI_ALIGN_CENTER, .gap = 8) {
            icon(ui, "banner-eye", CUI_ICON_EYE);
            char t[120];
            SF(t, sizeof t, STR_banner, KIT_TN("n", n));
            cui_text(ui, t, .color = CUI_RGBA(0x1b1d22ff), .size = KIT_FONT);
            if (nv && kit_icon_button(ui, open ? CUI_ICON_CHEVRON_UP : CUI_ICON_CHEVRON_DOWN, S(STR_viewers))) open = !open;
            cui_box(ui, .width = CUI_FILL) {}
            static double test_drop;   /* (tests: YREMOTE_TEST_DROP_ALL: the button pressed 3 s after the band showed) */
            if (!test_drop) test_drop = cui_time(ui);
            bool press = getenv("YREMOTE_TEST_DROP_ALL") && test_drop > 0 && cui_time(ui) - test_drop > 3;
            if (press) test_drop = -1;
            if (kit_button(ui, "banner-all", S(STR_banner_all), KIT_BUTTON_DANGER, A.host != NULL) || press)
                for (int i = 0; i < nv; i++) yr_host_drop(A.host, vs[i].slot);
        }
        if (open)
            for (int i = 0; i < nv; i++) {
                cui_row(ui, .width = CUI_FILL, .height = CUI_PX(30), .align = CUI_ALIGN_CENTER, .gap = 8) {
                    char line[300], d[32], f[48];
                    kit_duration_text(d, sizeof d, vs[i].seconds);
                    SF(f, sizeof f, STR_banner_for, KIT_TS("time", d));
                    yb_snprintf(line, sizeof line, "%s · %s%s%s%s%s · %s", vs[i].name[0] ? vs[i].name : vs[i].peer,
                                vs[i].grant & YR_PERM_CONTROL ? S(STR_banner_ctrl) : S(STR_banner_see),
                                vs[i].mute ? " · " : "", vs[i].mute ? S(STR_banner_muted) : "", vs[i].lock ? " · " : "",
                                vs[i].lock ? S(STR_banner_lock) : "", f);
                    cui_text(ui, line, .color = CUI_RGBA(0x1b1d22ff), .size = KIT_FONT_SMALL);
                    cui_box(ui, .width = CUI_FILL) {}
                    char id[24];
                    yb_snprintf(id, sizeof id, "banner-drop-%d", vs[i].slot);
                    if (kit_button(ui, id, S(STR_disconnect), KIT_BUTTON_DANGER, true)) yr_host_drop(A.host, vs[i].slot);
                }
            }
    }
    cui_request_wakeup(ui, 1.0f);   /* (its times; and gone when the last goes) */
    return hh;
}

void app_window(cui_ctx *ui, float w, float h) {
    const kit_palette *p = kit_pal();
    recent_note();
    uv_mutex_lock(&A.prompt_lock);
    bool fetched = A.W.fetched != NULL;
    uv_mutex_unlock(&A.prompt_lock);
    if (fetched) app_platform_take();
    {   /* the browser login's page, once, whichever page shows ("open again" on this computer's page) */
        char url[300] = "";
        uv_mutex_lock(&A.prompt_lock);
        if (A.W.link_url[0] && !A.W.link_opened) { A.W.link_opened = true; yb_snprintf(url, sizeof url, "%s", A.W.link_url); }
        uv_mutex_unlock(&A.prompt_lock);
        if (url[0] && getenv("YREMOTE_NO_OPEN")) fprintf(stderr, "yremote: link %s\n", url);   /* (tests: not the person's browser) */
        else if (url[0]) cui_app_open_url(url);
    }
    if (A.page == PAGE_CONN && (A.front < 0 || !A.conns[A.front].used)) A.page = PAGE_HOME;
    {   /* (device-home.md: the states asked again when the devices page comes into view or the window comes back) */
        static int was_page = -1;
        static bool was_focused = true;
        bool focused = cui_window_focused(ui);
        if ((A.page == PAGE_HOME && was_page != PAGE_HOME) || (focused && !was_focused)) list_now();
        was_page = A.page;
        was_focused = focused;
    }
    if (cui_shortcut(ui, CUI_MOD_PRIMARY | CUI_MOD_SHIFT, CUI_KEY_S)) A.sidebar = !A.sidebar;
    if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_N)) { A.page = PAGE_NEW; cui_request_component_focus(ui, cui_make_id(ui, "target")); }
    bool immersive = A.page == PAGE_CONN && (cui_app_is_fullscreen(A.app) || getenv("YREMOTE_TEST_IMMERSIVE"));
    if (!immersive) edge_open = bar_open = false;
    float margin = immersive ? 0 : KIT_MARGIN;
    float k = kit_fold_progress(ui, "sidebar", A.sidebar && !immersive);
    float total = w - 2 * margin;
    cui_column(ui, .width = CUI_PX(w), .height = CUI_PX(h)) {
    float bh = banner(ui, w);
    h -= bh;
    cui_box(ui, .width = CUI_PX(w), .height = CUI_PX(h), .bg = kit_c(p->frame_bg), .pad = margin) {
        kit_split_begin(ui, &(kit_split_opts){ .box = { .id = "frame", .width = CUI_FILL, .height = CUI_FILL }, .sized_first = true, .total = total,
                                             .size = SIDE_W, .k = k, .div = KIT_DIV_GAP, .gap = KIT_GAP,
                                             .side = { .id = "side-card", .bg = kit_c(p->sidebar_bg), .radius = KIT_RADIUS_ISLAND },
                                             .other = { .id = "page-card", .bg = kit_c(p->editor_bg), .radius = immersive ? 0 : KIT_RADIUS_ISLAND, .clip = true },
                                             .other_fill = true }, NULL);
        if (kit_split_part(ui, 0)) { sidebar(ui); kit_split_part_end(ui); }
        if (kit_split_part(ui, 1)) {
            float pw = total - (SIDE_W + KIT_GAP) * k;
            cui_column(ui, .width = CUI_FILL, .height = CUI_FILL) {
                if (A.page == PAGE_CONN) conn_page(ui, pw, h - 2 * margin, immersive);
                else {
                    if (!A.sidebar) {   /* (the way back to the sidebar, where the toolbar would have it) */
                        cui_row(ui, .width = CUI_FILL, .height = CUI_PX(BAR_H), .align = CUI_ALIGN_CENTER, .pad_left = 8) {
#ifdef __APPLE__
                            cui_gap(ui, 68);
#endif
                            if (kit_icon_button(ui, CUI_ICON_PANEL_LEFT, S(STR_show_sidebar))) A.sidebar = true;
                            cui_canvas_result r = cui_canvas(ui, "page-drag", CUI_FILL, CUI_FILL, NULL, NULL, 0);
                            if (r.pressed) cui_app_drag_window(NULL);
                        }
                    }
                    if (A.page == PAGE_ME) me_page(ui);
                    else if (A.page == PAGE_NEW) new_page(ui);
                    else devices_page(ui, pw);
                }
            }
            kit_split_part_end(ui);
        }
        kit_split_end(ui);
    }
    }
    rename_dialog(ui);
    prompt(ui);
}
