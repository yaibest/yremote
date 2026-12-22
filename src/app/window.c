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
} row_paint;

static void paint_row(cui_ctx *ui, cui_rect r, void *u) {
    const row_paint *w = u;
    const kit_palette *p = kit_pal();
    kit_item_band(ui, r, w->selected, true, w->hovered);
    float x = r.x + 10;
    cui_draw_icon(ui, w->icon, (cui_rect){ x, r.y, 18, r.h }, 16, kit_c(w->selected ? p->accent : p->text_muted));
    x += 28;
    float right = r.x + r.w - 10;
    if (w->note[0]) {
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

static bool row(cui_ctx *ui, const char *id, row_paint *w) {
    w->hovered = kit_hovering(ui, id);
    return kit_painted(ui, id, CUI_FILL, CUI_PX(ROW_H), paint_row, w, sizeof *w).clicked;
}

/* a small dim heading over the sidebar's lists, with a count */
static void heading(cui_ctx *ui, const char *text, int n) {
    char t[96];
    if (n > 0) yb_snprintf(t, sizeof t, "%s  %d", text, n);
    else yb_snprintf(t, sizeof t, "%s", text);
    cui_box(ui, .width = CUI_FILL, .pad_left = 10, .pad_top = 12, .pad_bottom = 4) kit_text(ui, t, .tone = KIT_TONE_DIM, .small = true);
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

static const char *target_icon(const char *target) { return strchr(target, ':') ? CUI_ICON_MONITOR : CUI_ICON_HASH; }

/* a recent one chosen: its target in the form, the key's field next (a key is never kept) */
static void recent_pick(cui_ctx *ui, int i) {
    yb_snprintf(A.target, sizeof A.target, "%s", A.recent.e[i].target);
    A.secret[0] = 0;
    A.page = PAGE_HOME;
    cui_request_component_focus(ui, cui_make_id(ui, "secret"));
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
        char code[160];
        yb_snprintf(code, sizeof code, "%s", A.W.code);
        uv_mutex_unlock(&A.prompt_lock);
        bool on_platform = A.plat_has_cred && (A.by_service || A.hosting);
        if (on_platform && num) {   /* (plans/08 Y2: what the other side types: the number, the code the first time) */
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
    }
}

static void conn_row(cui_ctx *ui, int i) {
    conn_ui *c = &A.conns[i];
    row_paint w;
    memset(&w, 0, sizeof w);
    uv_mutex_lock(&A.prompt_lock);
    yb_snprintf(w.name, sizeof w.name, "%s", c->name);
    uv_mutex_unlock(&A.prompt_lock);
    w.icon = target_icon(c->target);
    w.selected = A.page == PAGE_CONN && i == A.front;
    yr_viewer_stats st;
    memset(&st, 0, sizeof st);
    if (c->v) yr_viewer_stats_get(c->v, &st);
    if (c->state == YR_VS_LIVE) {
        yb_snprintf(w.sub, sizeof w.sub, "%s · %d ms%s%s", path_text(st.path), st.rtt_ms > 0 ? st.rtt_ms : 0,
                    i != A.front ? " · " : "", i != A.front ? S(STR_paused) : "");
        w.tone = st.path == YR_PATH_P2P ? 1 : 2;
    } else {
        const char *wt = why_text(c->why);
        yb_snprintf(w.sub, sizeof w.sub, "%s%s%s", state_text(c), wt[0] ? " · " : "", wt);
        w.tone = c->state == YR_VS_REFUSED || c->state == YR_VS_CLOSED ? 3 : 2;
    }
    char id[32];
    yb_snprintf(id, sizeof id, "conn-%d", i);
    if (row(ui, id, &w)) { app_front_set(i); A.page = PAGE_CONN; }
}

/* the account's YRemote computers (plans/08 Y4): one click connects by the number (pinned keys, or the owner's account) */
static void my_devices(cui_ctx *ui) {
    static yr_device d[50];
    uv_mutex_lock(&A.prompt_lock);
    int n = A.W.acct ? A.W.ndevices : 0;
    memcpy(d, A.W.devices, (size_t)n * sizeof d[0]);
    uint64_t me = A.W.number;
    uv_mutex_unlock(&A.prompt_lock);
    int shown = 0;
    for (int i = 0; i < n; i++) shown += d[i].number != me;
    if (!shown) return;
    heading(ui, S(STR_my_devices), shown);
    for (int i = 0; i < n; i++) {   /* (at most 50: no virtual list needed) */
        if (d[i].number == me) continue;   /* (this computer itself) */
        row_paint w;
        memset(&w, 0, sizeof w);
        char nt[32], num[48];
        number_text(d[i].number, nt, sizeof nt);
        SF(num, sizeof num, STR_number_n, KIT_TS("number", nt));
        yb_snprintf(w.name, sizeof w.name, "%s", d[i].name[0] ? d[i].name : nt);
        yb_snprintf(w.sub, sizeof w.sub, "%s · %s", num, d[i].online ? S(STR_online) : S(STR_offline));
        w.icon = CUI_ICON_MONITOR;
        w.tone = d[i].online ? 1 : 3;
        char id[32];
        yb_snprintf(id, sizeof id, "dev-%llu", (unsigned long long)d[i].number);
        if (row(ui, id, &w) && d[i].online) {   /* (connected to before: its keys are pinned, the number is enough;
                                                   * else the form with the number, the code still to type) */
            yb_snprintf(A.target, sizeof A.target, "%llu", (unsigned long long)d[i].number);
            A.secret[0] = 0;
            bool before = false;
            for (int k = 0; k < A.recent.n && !before; k++) before = !strcmp(A.recent.e[k].target, A.target);
            if (before) app_connect();
            else { A.page = PAGE_HOME; cui_request_component_focus(ui, cui_make_id(ui, "secret")); }
        }
    }
}

static void sidebar(cui_ctx *ui) {
    const kit_palette *p = kit_pal();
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
            if (kit_nav_item(ui, "new-conn", S(STR_new_connection), CUI_ICON_PLUS, A.page == PAGE_HOME)) {
                A.page = PAGE_HOME;
                cui_request_component_focus(ui, cui_make_id(ui, "target"));
            }
            int n = 0;
            for (int i = 0; i < CONNS_MAX; i++) n += A.conns[i].used;
            if (n) {
                heading(ui, S(STR_connected), n);
                for (int i = 0; i < CONNS_MAX; i++) if (A.conns[i].used) conn_row(ui, i);
            }
            my_devices(ui);
        }
        (void)p;
    }
}

/* ---- the connect page ---- */

static void home_page(cui_ctx *ui) {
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
                cui_gap(ui, 4);
                cui_row(ui, .width = CUI_FILL, .justify = CUI_JUSTIFY_END) {
                    if (kit_button(ui, "connect", S(STR_connect), KIT_BUTTON_PRIMARY, A.target[0] != 0)) go |= CUI_SUBMITTED;
                }
                if ((go & CUI_SUBMITTED) && A.target[0]) app_connect();
            }
            if (A.recent.n) {
                cui_column(ui, .width = CUI_FILL, .max_width = 720, .gap = 8) {
                    kit_text(ui, S(STR_recent_title), .tone = KIT_TONE_DIM, .small = true);
                    int forget = -1;
                    cui_box(ui, .dir = CUI_GRID, .width = CUI_FILL, .min_column_width = 210, .gap = 10) {
                        for (int i = 0; i < A.recent.n; i++) {   /* (at most YR_RECENT_MAX: no virtual list needed) */
                            row_paint w;
                            memset(&w, 0, sizeof w);
                            yb_snprintf(w.name, sizeof w.name, "%s", A.recent.e[i].name);
                            char when[32];
                            when_text(A.recent.e[i].last, when, sizeof when);
                            yb_snprintf(w.sub, sizeof w.sub, "%s%s%s", A.recent.e[i].target, when[0] ? " · " : "", when);
                            w.icon = target_icon(A.recent.e[i].target);
                            char id[32];
                            yb_snprintf(id, sizeof id, "tile-%d", i);
                            const kit_palette *p = kit_pal();
                            cui_box(ui, .width = CUI_FILL, .pad = 4, .radius = 9, .bg = kit_c(p->popup_bg), .border = 1,
                                    .border_color = kit_c(p->border)) {
                                if (row(ui, id, &w)) recent_pick(ui, i);
                                yb_snprintf(id, sizeof id, "tile-menu-%d", i);
                                kit_context_menu(ui, id) if (kit_menu_item(ui, S(STR_forget), .icon = CUI_ICON_X)) forget = i;
                            }
                        }
                    }
                    if (forget >= 0) { yr_recent_forget(&A.recent, forget); app_recent_save(); }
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
    uv_mutex_lock(&A.prompt_lock);
    yb_snprintf(name, sizeof name, "%s", c->name);
    uv_mutex_unlock(&A.prompt_lock);
    yr_display ds[YR_DISPLAYS_MAX];
    int cur = 0, nd = c->v && c->state == YR_VS_LIVE ? yr_viewer_displays(c->v, ds, YR_DISPLAYS_MAX, &cur) : 0;
    if (nd > 0) SF(out, cap, STR_tab_name, KIT_TS("name", name), KIT_TN("n", (c->want_display >= 0 ? c->want_display : cur) + 1));
    else yb_snprintf(out, cap, "%s", name);
}

typedef struct { kit_tab t; char name[160]; } tab_paint;
static void paint_tab(cui_ctx *ui, cui_rect r, void *u) {
    tab_paint *tp = u;
    tp->t.name = tp->name;
    kit_tab_paint(ui, r, &tp->t);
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
static void tabbar(cui_ctx *ui, conn_ui *c, const yr_viewer_stats *st, float w) {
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
        if (!A.sidebar) {
#ifdef __APPLE__
            cui_gap(ui, 68);   /* (the window's buttons, over this card while the sidebar is away) */
#endif
            if (kit_icon_button(ui, CUI_ICON_PANEL_LEFT, S(STR_show_sidebar))) A.sidebar = true;
        }
        float room = w - 260, used = 0;
        cui_vec2 m = cui_mouse_pos(ui);
        for (int i = 0; i < CONNS_MAX; i++) {
            if (!A.conns[i].used) continue;
            tab_paint tp;
            memset(&tp, 0, sizeof tp);
            tab_name(&A.conns[i], tp.name, sizeof tp.name);
            float tw = kit_tab_width(ui, tp.name);
            if (used + tw > room && used > 0) tw = KIT_TAB_MIN + KIT_TAB_GAP;   /* (no room: narrow, the name cut) */
            used += tw;
            tp.t.active = i == A.front;
            tp.t.trail = KIT_TAB_GAP;
            tp.t.busy = A.conns[i].state == YR_VS_CONNECTING || A.conns[i].state == YR_VS_ASKING;
            char id[24];
            yb_snprintf(id, sizeof id, "tab-%d", i);
            /* (its rectangle from the last frame: the hover and its close button's) */
            static cui_rect last[CONNS_MAX];
            cui_rect cr = kit_tab_close_rect(last[i], tp.t.trail);
            bool in = m.x >= last[i].x && m.y >= last[i].y && m.x < last[i].x + last[i].w && m.y < last[i].y + last[i].h;
            bool on_close = in && m.x >= cr.x && m.y >= cr.y && m.x < cr.x + cr.w && m.y < cr.y + cr.h;
            tp.t.hovered = in;
            tp.t.close_hovered = on_close;
            cui_canvas_result r = cui_canvas(ui, id, CUI_PX(tw), CUI_PX(KIT_TAB_HEIGHT), paint_tab, &tp, sizeof tp);
            last[i] = r.rect;
            if (r.clicked && on_close) app_conn_close_later(i);
            else if (r.clicked) { app_front_set(i); A.page = PAGE_CONN; }
            if (in) kit_tooltip(ui, S(STR_tab_close), 0);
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
                A.page = PAGE_HOME;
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

static void conn_page(cui_ctx *ui, float w, float h) {
    conn_ui *c = &A.conns[A.front];
    yr_viewer_stats st;
    memset(&st, 0, sizeof st);
    if (c->v) yr_viewer_stats_get(c->v, &st);
    rates(c, &st);
    tabbar(ui, c, &st, w);
    kit_separator(ui);
    float sh = h - BAR_H - 1;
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
        yr_remote_view_build(ui, &c->view, w, sh);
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
                            A.page = PAGE_HOME;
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
                    static bool pw_form;
                    if (!acct) {
                        char wait[160];
                        SF(wait, sizeof wait, STR_link_waiting, KIT_TS("code", lcode));
                        kit_setting_begin_ex(ui, "link", S(STR_login_label), &(kit_setting_opts){ .description = lcode[0] ? wait : busy ? S(STR_logging_in) : lerr[0] ? lerr : S(STR_login_desc) });
                        if (lurl[0] && kit_button(ui, "link-again", S(STR_link_open_again), KIT_BUTTON_GHOST, true)) cui_app_open_url(lurl);
                        if (!lcode[0] && kit_button(ui, "link-go", S(STR_link_login), KIT_BUTTON_PRIMARY, !linking && !busy)) app_link_login();
                        kit_setting_end(ui);
                        if (!pw_form) {
                            if (kit_link(ui, "pw-login-show", S(STR_pw_login))) pw_form = true;
                        }
                    }
                    if (pw_form && !acct) {
                        kit_setting_begin_ex(ui, "login", S(STR_pw_login), &(kit_setting_opts){ .description = busy ? S(STR_logging_in) : lerr[0] ? lerr : NULL });
                        int go = 0;
                        cui_column(ui, .width = CUI_PX(200), .gap = 6) {
                            go |= kit_input(ui, "login-user", user, sizeof user, .placeholder = S(STR_login_field), .framed = true);
                            go |= kit_input(ui, "login-pass", pass, sizeof pass, .placeholder = S(STR_password_field), .framed = true, .password = true);
                        }
                        if (kit_button(ui, "login-go", S(STR_login), KIT_BUTTON_PRIMARY, user[0] && pass[0] && !busy)) go |= CUI_SUBMITTED;
                        if ((go & CUI_SUBMITTED) && user[0] && pass[0] && !busy) { app_login(user, pass); memset(pass, 0, sizeof pass); }
                        kit_setting_end(ui);
                    }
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
        app_saved_note(c);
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
    if (cui_shortcut(ui, CUI_MOD_PRIMARY | CUI_MOD_SHIFT, CUI_KEY_S)) A.sidebar = !A.sidebar;
    if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_N)) { A.page = PAGE_HOME; cui_request_component_focus(ui, cui_make_id(ui, "target")); }
    float k = kit_fold_progress(ui, "sidebar", A.sidebar);
    float total = w - 2 * KIT_MARGIN;
    cui_column(ui, .width = CUI_PX(w), .height = CUI_PX(h)) {
    float bh = banner(ui, w);
    h -= bh;
    cui_box(ui, .width = CUI_PX(w), .height = CUI_PX(h), .bg = kit_c(p->frame_bg), .pad = KIT_MARGIN) {
        kit_split_begin(ui, &(kit_split_opts){ .box = { .id = "frame", .width = CUI_FILL, .height = CUI_FILL }, .sized_first = true, .total = total,
                                             .size = SIDE_W, .k = k, .div = KIT_DIV_GAP, .gap = KIT_GAP,
                                             .side = { .id = "side-card", .bg = kit_c(p->sidebar_bg), .radius = KIT_RADIUS_ISLAND },
                                             .other = { .id = "page-card", .bg = kit_c(p->editor_bg), .radius = KIT_RADIUS_ISLAND, .clip = true },
                                             .other_fill = true }, NULL);
        if (kit_split_part(ui, 0)) { sidebar(ui); kit_split_part_end(ui); }
        if (kit_split_part(ui, 1)) {
            float pw = total - (A.sidebar ? SIDE_W + KIT_GAP : 0) * k;
            cui_column(ui, .width = CUI_FILL, .height = CUI_FILL) {
                if (A.page == PAGE_CONN) conn_page(ui, pw, h - 2 * KIT_MARGIN);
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
                    else home_page(ui);
                }
            }
            kit_split_part_end(ui);
        }
        kit_split_end(ui);
    }
    }
    prompt(ui);
}
