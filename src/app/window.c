/* The window (docs/design/app.md, research/yremote-界面设计.html): cui-kit's parts on its theme, ycode's family.
 *
 *   the frame         two cards on the frame's color: the sidebar (it folds away, ⌘⇧S) and the content page
 *   the sidebar       this computer's card (taking connections, its address and key, who is connected), a new
 *                     connection, the computers connected now (their path and delay), the recent ones
 *   the pages         connect (a form, the recent ones as tiles), the computer in front (a toolbar over its
 *                     picture: path, delay, view or control, clipboard, a file, fit, disconnect), this computer
 *                     (taking connections, unattended, macOS permissions)
 *   the prompt        a viewer asking: what it may do, as boxes (see, control, sound first: decisions A3), a countdown
 *
 * Views use cui-kit; CUI directly only for layout and canvases (cui-kit's rule). Words: S(STR_*). */
#include <cuikit/kit.h>   /* (before app.h: see `small` below) */
#include "app/app.h"
#include "base/util.h"
#include "os/capture.h"
#include "os/inject.h"
#include "os/svc.h"
#include "os/time.h"
#include "proto/caps.h"
#include "proto/policy.h"
#include "service/conf.h"
#include "ui/strings.h"

#include <cuikit/kit.h>
#include <cuikit/look.h>
#include <cuikit/metrics.h>
#include <cuikit/split.h>

#include <stdio.h>
#include <string.h>
#include <time.h>

/* (Windows: rpcndr.h, through uv.h and windows.h, makes `small` a macro; cui-kit's kit_text_opts has a field of that
 * name. The kit's headers come first here (their own include of kit.h sees no macro when uv.h came later)) */
#ifdef small
#undef small
#endif

#define SIDE_W 264.0f         /* the sidebar's card */
#define FORM_W 440.0f         /* the connect form */
#define PAGE_W 660.0f         /* this computer's page */
#define BAR_H UI_TOP_BAR      /* the toolbar over a picture (the cards' first row) */
#define ROW_H 44.0f           /* a computer's row: its name and a line under it */
#define TILE_H 66.0f
#define HINT_S 3.0            /* the keyboard hint shows this long after the picture takes the keys */
#define FILE_CARD_S 4.0       /* a file's card stays this long after it ended */
#define STAGE_BG 0x101216ffu  /* behind a picture: dark in both themes (a screen is shown on it) */

/* ---- small painted parts ---- */

static cui_color tone(int t) {   /* a state's dot: 0 none, 1 good, 2 a warning, 3 off */
    const yc_palette *p = ui_pal();
    return t == 1 ? ui_c(p->git[YC_GIT_ADDED]) : t == 2 ? ui_c(p->warning) : t == 3 ? ui_c(p->text_dim) : CUI_RGBA(0);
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
static void dot(cui_ctx *ui, const char *id, int t) {
    dot_paint d = { t };
    cui_canvas(ui, id, CUI_PX(14), CUI_PX(14), paint_dot, &d, sizeof d);
}

/* a CUI icon in the muted color, 16 in a 20 square */
typedef struct { const char *icon; } icon_paint;
static void paint_icon(cui_ctx *ui, cui_rect r, void *u) {
    cui_draw_icon(ui, ((const icon_paint *)u)->icon, r, 16, ui_c(ui_pal()->text_muted));
}
static void icon(cui_ctx *ui, const char *id, const char *name) {
    icon_paint ip = { name };
    cui_canvas(ui, id, CUI_PX(20), CUI_PX(20), paint_icon, &ip, sizeof ip);
}

/* the key in groups of four, large, in the code font (read out to the other side) */
typedef struct { char text[40]; float size; } key_paint;
static void paint_key(cui_ctx *ui, cui_rect r, void *u) {
    const key_paint *k = u;
    cui_draw_text(ui, CUI_FONT_MONO, k->size, (cui_vec2){ r.x, ui_text_top(ui, CUI_FONT_MONO, k->size, r.y, r.h) },
                  ui_c(ui_pal()->text), k->text, -1);
}
static void key_text(cui_ctx *ui, const char *id, const char *key, float size) {
    key_paint k;
    memset(&k, 0, sizeof k);
    k.size = size;
    size_t o = 0;
    for (size_t i = 0; key[i] && o + 2 < sizeof k.text; i++) {
        if (i && i % 4 == 0) k.text[o++] = ' ';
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
    const yc_palette *p = ui_pal();
    kit_item_band(ui, r, w->selected, true, w->hovered);
    float x = r.x + 10;
    cui_draw_icon(ui, w->icon, (cui_rect){ x, r.y, 18, r.h }, 16, ui_c(w->selected ? p->accent : p->text_muted));
    x += 28;
    float right = r.x + r.w - 10;
    if (w->note[0]) {
        float nw = cui_measure_text(ui, CUI_FONT_BODY, UI_FONT_SMALL, w->note, -1).width;
        cui_draw_text(ui, CUI_FONT_BODY, UI_FONT_SMALL, (cui_vec2){ right - nw, ui_text_top(ui, CUI_FONT_BODY, UI_FONT_SMALL, r.y, r.h) },
                      ui_c(p->text_dim), w->note, -1);
        right -= nw + 8;
    }
    char fit[160];
    ui_fit_text(ui, CUI_FONT_MEDIUM, UI_FONT, w->name, right - x, false, fit, sizeof fit);
    cui_draw_text(ui, CUI_FONT_MEDIUM, UI_FONT, (cui_vec2){ x, ui_text_top(ui, CUI_FONT_MEDIUM, UI_FONT, r.y + 3, 20) }, ui_c(p->text), fit, -1);
    float sx = x;
    if (w->tone) {
        float cy = r.y + 31;
        cui_draw_rect(ui, (cui_rect){ sx, cy - 3, 6, 6 }, CUI_CORNERS(3), tone(w->tone));
        sx += 11;
    }
    ui_fit_text(ui, CUI_FONT_BODY, UI_FONT_SMALL, w->sub, right - sx, false, fit, sizeof fit);
    cui_draw_text(ui, CUI_FONT_BODY, UI_FONT_SMALL, (cui_vec2){ sx, ui_text_top(ui, CUI_FONT_BODY, UI_FONT_SMALL, r.y + 21, 20) },
                  ui_c(p->text_muted), fit, -1);
}

static bool row(cui_ctx *ui, const char *id, row_paint *w) {
    w->hovered = ui_hovering(ui, id);
    return ui_painted(ui, id, CUI_FILL, CUI_PX(ROW_H), paint_row, w, sizeof *w).clicked;
}

/* a small dim heading over the sidebar's lists, with a count */
static void heading(cui_ctx *ui, const char *text, int n) {
    char t[96];
    if (n > 0) yr_snprintf(t, sizeof t, "%s  %d", text, n);
    else yr_snprintf(t, sizeof t, "%s", text);
    cui_box(ui, .width = CUI_FILL, .pad_left = 10, .pad_top = 12, .pad_bottom = 4) kit_text(ui, t, .tone = KIT_TONE_DIM, .small = true);
}

static const char *path_text(int p) {
    return p == YR_PATH_P2P ? S(STR_PATH_P2P) : p == YR_PATH_UDP_RELAY ? S(STR_PATH_RELAY) : p == YR_PATH_WS_RELAY ? S(STR_PATH_WS)
         : S(STR_PATH_NONE);
}

static const char *state_text(const conn_ui *c) {
    switch (c->state) {
    case YR_VS_CONNECTING: return c->was_live ? S(STR_RECONNECTING) : S(STR_CONNECTING);
    case YR_VS_ASKING: return S(STR_ASKING);
    case YR_VS_REFUSED: return S(STR_REFUSED);
    case YR_VS_CLOSED: return S(STR_CLOSED);
    default: return "";
    }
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
    if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday) yr_snprintf(out, cap, "%02d:%02d", a.tm_hour, a.tm_min);
    else if ((a.tm_year == b.tm_year && a.tm_yday + 1 == b.tm_yday)) yr_snprintf(out, cap, "%s", S(STR_YESTERDAY));
    else yr_snprintf(out, cap, "%02d-%02d", a.tm_mon + 1, a.tm_mday);
}

static const char *target_icon(const char *target) { return strchr(target, ':') ? CUI_ICON_MONITOR : CUI_ICON_HASH; }

/* a recent one chosen: its target in the form, the key's field next (a key is never kept) */
static void recent_pick(cui_ctx *ui, int i) {
    yr_snprintf(A.target, sizeof A.target, "%s", A.recent.e[i].target);
    A.secret[0] = 0;
    A.page = PAGE_HOME;
    cui_request_component_focus(ui, cui_make_id(ui, "secret"));
}

/* ---- the sidebar ---- */

static void me_card(cui_ctx *ui) {
    const yc_palette *p = ui_pal();
    cui_column(ui, .width = CUI_FILL, .pad = 10, .gap = 2, .radius = 9, .bg = ui_c(p->group_bg), .border = 1, .border_color = ui_c(p->border)) {
        char title[200];
        yr_snprintf(title, sizeof title, S(STR_ME_TITLE), A.name);
        cui_row(ui, .width = CUI_FILL, .gap = 6, .align = CUI_ALIGN_CENTER) {
            dot(ui, "me-dot", A.by_service || A.hosting ? 1 : A.host_err[0] ? 2 : 3);
            cui_box(ui, .width = CUI_FILL) kit_text(ui, title, .medium = true, .nowrap = true);
            if (!A.by_service && kit_switch(ui, "me-switch", A.hosting)) app_hosting_set(!A.hosting);
        }
        if (A.hosting) {
            char addr[96];
            yr_snprintf(addr, sizeof addr, "%s:%d", A.ip[0] ? A.ip : "127.0.0.1", YR_DIRECT_PORT);
            cui_gap(ui, 6);
            kit_text(ui, S(STR_ADDRESS), .tone = KIT_TONE_DIM, .small = true);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                cui_box(ui, .width = CUI_FILL) kit_text(ui, addr, .mono = true, .nowrap = true);
                kit_copy_button(ui, "copy-addr", addr);
            }
            cui_gap(ui, 4);
            kit_text(ui, S(STR_KEY), .tone = KIT_TONE_DIM, .small = true);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER) {
                cui_box(ui, .width = CUI_FILL, .clip = true) key_text(ui, "me-key", A.key, 17);
                kit_copy_button(ui, "copy-key", A.key);
                if (kit_icon_button(ui, CUI_ICON_REFRESH_CW, S(STR_NEW_KEY))) app_key_renew();
            }
        } else {
            cui_gap(ui, 4);
            kit_text(ui, A.by_service ? S(STR_BY_SERVICE_SHORT) : A.host_err[0] ? A.host_err : S(STR_OFF_LINE),
                     .tone = A.host_err[0] && !A.by_service ? KIT_TONE_WARNING : KIT_TONE_MUTED, .small = true, .fill = true);
        }
        cui_gap(ui, 6);
        kit_separator(ui);
        cui_gap(ui, 2);
        uv_mutex_lock(&A.prompt_lock);
        int n = A.viewers;
        uv_mutex_unlock(&A.prompt_lock);
        char line[96];
        if (n) yr_snprintf(line, sizeof line, S(STR_VIEWERS_N), n);
        else yr_snprintf(line, sizeof line, "%s", S(STR_ME_SETTINGS));
        if (kit_nav_item(ui, "me-page", line, n ? CUI_ICON_EYE : CUI_ICON_SETTINGS, A.page == PAGE_ME)) A.page = PAGE_ME;
    }
}

static void conn_row(cui_ctx *ui, int i) {
    conn_ui *c = &A.conns[i];
    row_paint w;
    memset(&w, 0, sizeof w);
    uv_mutex_lock(&A.prompt_lock);
    yr_snprintf(w.name, sizeof w.name, "%s", c->name);
    uv_mutex_unlock(&A.prompt_lock);
    w.icon = target_icon(c->target);
    w.selected = A.page == PAGE_CONN && i == A.front;
    yr_viewer_stats st;
    memset(&st, 0, sizeof st);
    if (c->v) yr_viewer_stats_get(c->v, &st);
    if (c->state == YR_VS_LIVE) {
        yr_snprintf(w.sub, sizeof w.sub, "%s · %d ms%s%s", path_text(st.path), st.rtt_ms > 0 ? st.rtt_ms : 0,
                    i != A.front ? " · " : "", i != A.front ? S(STR_PAUSED) : "");
        w.tone = st.path == YR_PATH_P2P ? 1 : 2;
    } else {
        yr_snprintf(w.sub, sizeof w.sub, "%s%s%s", state_text(c), c->why[0] ? " · " : "", c->why);
        w.tone = c->state == YR_VS_REFUSED || c->state == YR_VS_CLOSED ? 3 : 2;
    }
    char id[32];
    yr_snprintf(id, sizeof id, "conn-%d", i);
    if (row(ui, id, &w)) { app_front_set(i); A.page = PAGE_CONN; }
}

static void sidebar(cui_ctx *ui) {
    const yc_palette *p = ui_pal();
    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .pad_x = 8, .pad_bottom = 8) {
        /* the first row: the window's buttons (macOS: drawn by the system over this card), the empty part moves the window */
        cui_row(ui, .width = CUI_FILL, .height = CUI_PX(UI_TOP_BAR), .align = CUI_ALIGN_CENTER) {
            cui_canvas_result r = cui_canvas(ui, "side-drag", CUI_FILL, CUI_FILL, NULL, NULL, 0);
            if (r.pressed) cui_app_drag_window(NULL);
            if (kit_icon_button(ui, CUI_ICON_PANEL_LEFT, S(STR_HIDE_SIDEBAR))) A.sidebar = false;
        }
        cui_scroll(ui, .id = "side-scroll", .width = CUI_FILL, .height = CUI_FILL, .fade_edges = true) {
            me_card(ui);
            cui_gap(ui, 8);
            if (kit_nav_item(ui, "new-conn", S(STR_NEW_CONNECTION), CUI_ICON_PLUS, A.page == PAGE_HOME)) {
                A.page = PAGE_HOME;
                cui_request_component_focus(ui, cui_make_id(ui, "target"));
            }
            int n = 0;
            for (int i = 0; i < CONNS_MAX; i++) n += A.conns[i].used;
            if (n) {
                heading(ui, S(STR_CONNECTED), n);
                for (int i = 0; i < CONNS_MAX; i++) if (A.conns[i].used) conn_row(ui, i);
            }
        }
        (void)p;
    }
}

/* ---- the connect page ---- */

static void home_page(cui_ctx *ui) {
    cui_scroll(ui, .id = "home-scroll", .width = CUI_FILL, .height = CUI_FILL) {
        cui_column(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .pad_x = 24, .pad_top = 72, .pad_bottom = 32, .gap = 36) {
            cui_column(ui, .width = CUI_FILL, .max_width = FORM_W, .gap = 8) {
                kit_title(ui, S(STR_CONNECT_TO));
                kit_text(ui, S(STR_CONNECT_HINT), .tone = KIT_TONE_MUTED, .fill = true);
                cui_gap(ui, 8);
                int go = 0;
                go |= kit_input(ui, "target", A.target, sizeof A.target, .placeholder = S(STR_HOST_FIELD), .framed = true, .height = 34);
                go |= kit_input(ui, "secret", A.secret, sizeof A.secret, .placeholder = S(STR_KEY_FIELD), .framed = true, .height = 34);
                if (A.want_access)
                    go |= kit_input(ui, "access", A.access, sizeof A.access, .placeholder = S(STR_PW_FIELD), .framed = true, .height = 34,
                                    .password = true);
                else if (kit_link(ui, "want-access", S(STR_HAS_PW))) {
                    A.want_access = true;
                    cui_request_component_focus(ui, cui_make_id(ui, "access"));
                }
                cui_gap(ui, 4);
                cui_row(ui, .width = CUI_FILL, .justify = CUI_JUSTIFY_END) {
                    if (kit_button(ui, "connect", S(STR_CONNECT), KIT_BUTTON_PRIMARY, A.target[0] != 0)) go |= CUI_SUBMITTED;
                }
                if ((go & CUI_SUBMITTED) && A.target[0]) app_connect();
            }
            if (A.recent.n) {
                cui_column(ui, .width = CUI_FILL, .max_width = 720, .gap = 8) {
                    kit_text(ui, S(STR_RECENT_TITLE), .tone = KIT_TONE_DIM, .small = true);
                    int forget = -1;
                    cui_box(ui, .dir = CUI_GRID, .width = CUI_FILL, .min_column_width = 210, .gap = 10) {
                        for (int i = 0; i < A.recent.n; i++) {   /* (at most YR_RECENT_MAX: no virtual list needed) */
                            row_paint w;
                            memset(&w, 0, sizeof w);
                            yr_snprintf(w.name, sizeof w.name, "%s", A.recent.e[i].name);
                            char when[32];
                            when_text(A.recent.e[i].last, when, sizeof when);
                            yr_snprintf(w.sub, sizeof w.sub, "%s%s%s", A.recent.e[i].target, when[0] ? " · " : "", when);
                            w.icon = target_icon(A.recent.e[i].target);
                            char id[32];
                            yr_snprintf(id, sizeof id, "tile-%d", i);
                            const yc_palette *p = ui_pal();
                            cui_box(ui, .width = CUI_FILL, .pad = 4, .radius = 9, .bg = ui_c(p->popup_bg), .border = 1,
                                    .border_color = ui_c(p->border)) {
                                if (row(ui, id, &w)) recent_pick(ui, i);
                                yr_snprintf(id, sizeof id, "tile-menu-%d", i);
                                kit_context_menu(ui, id) if (kit_menu_item(ui, S(STR_FORGET), .icon = CUI_ICON_X)) forget = i;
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
    const yc_palette *p = ui_pal();
    cui_draw_rect_border(ui, r, CUI_CORNERS(r.h / 2), ui_c(p->group_bg), ui_c(p->border), 1);
    float x = r.x + 10;
    if (c->tone) { cui_draw_rect(ui, (cui_rect){ x, r.y + r.h / 2 - 3, 6, 6 }, CUI_CORNERS(3), tone(c->tone)); x += 11; }
    cui_draw_text(ui, CUI_FONT_BODY, UI_FONT_SMALL, (cui_vec2){ x, ui_text_top(ui, CUI_FONT_BODY, UI_FONT_SMALL, r.y, r.h) },
                  ui_c(p->text_muted), c->text, -1);
}
static cui_rect chip(cui_ctx *ui, const char *id, const char *text, int t, float most) {
    chip_paint c;
    memset(&c, 0, sizeof c);
    yr_snprintf(c.text, sizeof c.text, "%s", text);
    c.tone = t;
    float w = cui_measure_text(ui, CUI_FONT_BODY, UI_FONT_SMALL, c.text, -1).width + 20 + (t ? 11 : 0);
    if (w > most) w = most;
    return cui_canvas(ui, id, CUI_PX(w), CUI_PX(24), paint_chip, &c, sizeof c).rect;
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

static void toolbar(cui_ctx *ui, conn_ui *c, const yr_viewer_stats *st, float w) {
    bool narrow = w < 720;
    cui_row(ui, .width = CUI_FILL, .height = CUI_PX(BAR_H), .align = CUI_ALIGN_CENTER, .pad_left = A.sidebar ? 12 : 8, .pad_right = 8, .gap = 6) {
        if (!A.sidebar) {
#ifdef __APPLE__
            cui_gap(ui, 68);   /* (the window's buttons, over this card while the sidebar is away) */
#endif
            if (kit_icon_button(ui, CUI_ICON_PANEL_LEFT, S(STR_SHOW_SIDEBAR))) A.sidebar = true;
        }
        char name[128];
        uv_mutex_lock(&A.prompt_lock);
        yr_snprintf(name, sizeof name, "%s", c->name);
        uv_mutex_unlock(&A.prompt_lock);
        cui_box(ui, .max_width = narrow ? 140 : 260, .clip = true) kit_text(ui, name, .medium = true, .nowrap = true);
        char line[160];
        int t = 0;
        if (c->state == YR_VS_LIVE) {
            t = st->path == YR_PATH_P2P ? 1 : 2;
            if (narrow) yr_snprintf(line, sizeof line, "%d ms", st->rtt_ms > 0 ? st->rtt_ms : 0);
            else yr_snprintf(line, sizeof line, "%s %d ms · %.0f fps · %.1f Mbit/s", path_text(st->path), st->rtt_ms > 0 ? st->rtt_ms : 0,
                             c->fps, c->mbps);
        } else {
            t = c->state == YR_VS_CLOSED || c->state == YR_VS_REFUSED ? 3 : 2;
            yr_snprintf(line, sizeof line, "%s", state_text(c));
        }
        cui_rect cr = chip(ui, "conn-chip", line, t, narrow ? 120 : 360);
        double tot = c->view.last_total_ms;   /* (capture -> decoded holds only on one clock, this computer's own) */
        if (c->state == YR_VS_LIVE && tot > 0 && tot < 2000) {
            char tip[96];
            yr_snprintf(tip, sizeof tip, S(STR_LATENCY_TIP), tot);
            kit_tooltip_rect(ui, tip, 0, cr);
        }
        cui_canvas_result dr = cui_canvas(ui, "bar-drag", CUI_FILL, CUI_FILL, NULL, NULL, 0);   /* (the empty part moves the window) */
        if (dr.pressed) cui_app_drag_window(NULL);
        if (c->state == YR_VS_LIVE && c->view.control) {
            const char *vc[2] = { S(STR_VIEW_ONLY), S(STR_CONTROL) };
            int i = c->view.view_only ? 0 : 1;
            if (kit_segmented(ui, "view-control", vc, 2, &i)) c->view.view_only = i == 0;
        }
        if (c->state == YR_VS_LIVE) {
            if (cui_icon_button(ui, CUI_ICON_CLIPBOARD, .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM, .selected = A.clip_on,
                                .tooltip = S(STR_CLIP_SYNC)))
                A.clip_on = !A.clip_on;
            if (kit_icon_button(ui, CUI_ICON_UPLOAD, S(STR_SEND_FILE))) {
                char path[1100];
                if (cui_app_file_dialog(A.app, &(cui_file_dialog_opts){ .kind = CUI_FILE_OPEN, .title = S(STR_CHOOSE_FILE) }, path, sizeof path))
                    yr_viewer_send_file(c->v, path);
            }
            if (!narrow) {
                const char *fa[2] = { S(STR_FIT), S(STR_ACTUAL) };
                int i = c->view.fit ? 0 : 1;
                if (kit_segmented(ui, "fit", fa, 2, &i)) c->view.fit = i == 0;
            }
        }
        if (kit_button(ui, "disconnect", S(STR_DISCONNECT), KIT_BUTTON_DANGER, true)) app_conn_close(A.front);
    }
}

/* a card over the picture: a title, a line under it, a meter while something goes (pct < 0 none) */
static void over_card(cui_ctx *ui, const char *title, const char *sub, int pct, float k) {
    const yc_palette *p = ui_pal();
    cui_column(ui, .width = CUI_PX(300), .pad = 12, .gap = 6, .radius = 10, .bg = ui_c(p->popup_bg), .border = 1, .border_color = ui_c(p->border),
               .elevation = CUI_ELEVATION_FLOATING, .opacity = k > 0.01f ? k : 0.01f) {
        kit_text(ui, title, .medium = true, .nowrap = true);
        if (pct >= 0) {
            char id[16];
            yr_snprintf(id, sizeof id, "meter");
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
    toolbar(ui, c, &st, w);
    kit_separator(ui);
    float sh = h - BAR_H - 1;
    c->view.dim = c->state != YR_VS_LIVE;
    c->view.ring = ui_c(ui_pal()->accent);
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
    yr_snprintf(fl, sizeof fl, "%s", c->file_line);
    pct = c->file_pct;
    uv_mutex_unlock(&A.prompt_lock);
    if (strcmp(fl, c->file_seen)) { yr_snprintf(c->file_seen, sizeof c->file_seen, "%s", fl); c->file_t = now; }
    float file_k = fl[0] ? (pct >= 0 ? 1 : (float)(1 - (now - c->file_t - FILE_CARD_S) / 0.3)) : 0;
    if (file_k > 1) file_k = 1;
    if (file_k < 0) file_k = 0;
    if (file_k > 0 && pct < 0) cui_request_wakeup(ui, 0.1f);

    cui_box(ui, .dir = CUI_STACK, .width = CUI_FILL, .height = CUI_PX(sh), .bg = CUI_RGBA(STAGE_BG), .clip = true) {
        yr_remote_view_build(ui, &c->view, w, sh);
        if (c->state != YR_VS_LIVE) {   /* (connecting, asking, reconnecting, ended: a card over the last picture) */
            cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
                const char *sub = c->state == YR_VS_CONNECTING ? (c->was_live ? S(STR_RECONNECT_BODY) : S(STR_CONNECTING_BODY)) : c->why;
                over_card(ui, state_text(c), sub, -1, 1);
                if (c->state == YR_VS_CLOSED || c->state == YR_VS_REFUSED) {
                    cui_gap(ui, 10);
                    cui_row(ui, .gap = 8) {
                        if (kit_button(ui, "again", S(STR_TRY_AGAIN), KIT_BUTTON_PRIMARY, true)) {
                            yr_snprintf(A.target, sizeof A.target, "%s", c->target);
                            app_conn_close(A.front);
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
                yr_snprintf(nm, sizeof nm, "%s", c->name);
                uv_mutex_unlock(&A.prompt_lock);
                yr_snprintf(t, sizeof t, S(STR_KEYS_REMOTE), nm, keys);
                cui_row(ui, .pad_x = 12, .pad_y = 6, .radius = 14, .bg = CUI_RGBA(0x16181dd8), .opacity = hint_k)
                    cui_text(ui, t, .color = CUI_RGBA(0xe6e8ecff), .size = UI_FONT_SMALL);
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

static void open_privacy(const char *pane) {
    char url[160];
    yr_snprintf(url, sizeof url, "x-apple.systempreferences:com.apple.preference.security?%s", pane);
    cui_app_open_url(url);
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
                    kit_title(ui, S(STR_THIS_COMPUTER));
                    kit_text(ui, S(STR_ME_SUB), .tone = KIT_TONE_MUTED, .fill = true);
                }
                uv_mutex_lock(&A.prompt_lock);
                int n = A.viewers;
                char fl[200];
                yr_snprintf(fl, sizeof fl, "%s", A.host_file);
                uv_mutex_unlock(&A.prompt_lock);
                kit_section(ui, S(STR_SEC_NOW)) {
                    if (!n) kit_setting_empty(ui, S(STR_NO_VIEWERS_ROW));
                    else {
                        char line[96];
                        yr_snprintf(line, sizeof line, S(STR_VIEWERS_N), n);
                        kit_setting_begin_ex(ui, "viewers", line, &(kit_setting_opts){ .description = fl[0] ? fl : S(STR_FILE_FROM_HERE) });
                        if (kit_button(ui, "drop-all", S(STR_DISCONNECT_ALL), KIT_BUTTON_DANGER, A.hosting)) {
                            app_hosting_set(false);
                            app_hosting_set(true);
                        }
                        kit_setting_end(ui);
                    }
                }
                kit_section(ui, S(STR_SEC_ACCEPT)) {
                    if (A.by_service) kit_section_note(ui, S(STR_BY_SERVICE));
                    else {
                        kit_setting_begin_ex(ui, "hosting", S(STR_HOSTING), &(kit_setting_opts){ .description = A.host_err[0] ? A.host_err : S(STR_HOSTING_DESC) });
                        if (kit_switch(ui, "hosting-sw", A.hosting)) app_hosting_set(!A.hosting);
                        kit_setting_end(ui);
                    }
                    if (A.hosting) {
                        char addr[96];
                        yr_snprintf(addr, sizeof addr, "%s:%d", A.ip[0] ? A.ip : "127.0.0.1", YR_DIRECT_PORT);
                        kit_setting_begin_ex(ui, "address", S(STR_ADDRESS), &(kit_setting_opts){ .description = S(STR_ADDRESS_DESC) });
                        kit_text(ui, addr, .mono = true, .nowrap = true);
                        kit_copy_button(ui, "copy-addr2", addr);
                        kit_setting_end(ui);
                        kit_setting_begin_ex(ui, "key", S(STR_KEY), &(kit_setting_opts){ .description = S(STR_KEY_DESC) });
                        key_text(ui, "me-key2", A.key, 13);
                        kit_copy_button(ui, "copy-key2", A.key);
                        if (kit_icon_button(ui, CUI_ICON_REFRESH_CW, S(STR_NEW_KEY))) app_key_renew();
                        kit_setting_end(ui);
                    }
                }
                kit_section(ui, S(STR_SEC_UNATTENDED)) {
                    kit_setting_begin_ex(ui, "pw", S(STR_ACCESS_PW), &(kit_setting_opts){ .description = A.pw_short ? S(STR_PW_SHORT) : S(STR_PW_DESC) });
                    if (A.pw_editing) {
                        cui_box(ui, .width = CUI_PX(180)) {
                            int r = kit_input(ui, "new-pw", A.new_pw, sizeof A.new_pw, .placeholder = S(STR_PW_SHORT), .framed = true, .password = true,
                                              .autofocus = true);
                            if (r & CUI_SUBMITTED) {
                                app_password_set(A.new_pw);
                                if (!A.pw_short) { memset(A.new_pw, 0, sizeof A.new_pw); A.pw_editing = false; }
                            }
                        }
                        if (kit_button(ui, "pw-cancel", S(STR_CANCEL), KIT_BUTTON_GHOST, true)) {
                            memset(A.new_pw, 0, sizeof A.new_pw);
                            A.pw_editing = A.pw_short = false;
                        }
                        if (kit_button(ui, "pw-set", S(STR_SET), KIT_BUTTON_PRIMARY, A.new_pw[0] != 0)) {
                            app_password_set(A.new_pw);
                            if (!A.pw_short) { memset(A.new_pw, 0, sizeof A.new_pw); A.pw_editing = false; }
                        }
                    } else {
                        status(ui, A.has_pw ? S(STR_PW_IS_SET) : S(STR_PW_NONE), A.has_pw ? 1 : 0);
                        if (kit_button(ui, "pw-change", A.has_pw ? S(STR_CHANGE) : S(STR_SET), KIT_BUTTON_NEUTRAL, true)) A.pw_editing = true;
                        if (A.has_pw && kit_button(ui, "pw-clear", S(STR_CLEAR), KIT_BUTTON_GHOST, true)) app_password_clear();
                    }
                    kit_setting_end(ui);
                    kit_setting_begin_ex(ui, "svc", S(STR_SERVICE), &(kit_setting_opts){ .description = S(STR_SERVICE_DESC) });
                    status(ui, A.by_service ? S(STR_INSTALLED) : S(STR_NOT_INSTALLED), A.by_service ? 1 : 0);
                    kit_setting_end(ui);
                }
#ifdef __APPLE__
                kit_section(ui, S(STR_SEC_PERMS)) {
                    kit_setting_begin_ex(ui, "perm-screen", S(STR_PERM_SCREEN), &(kit_setting_opts){ .description = S(STR_PERM_SCREEN_DESC) });
                    status(ui, A.screen_ok ? S(STR_ALLOWED) : S(STR_NOT_ALLOWED), A.screen_ok ? 1 : 2);
                    if (!A.screen_ok && kit_button(ui, "perm-screen-go", S(STR_OPEN_SETTINGS), KIT_BUTTON_NEUTRAL, true)) {
                        if (!yr_capture_allowed(true)) open_privacy("Privacy_ScreenCapture");
                    }
                    kit_setting_end(ui);
                    kit_setting_begin_ex(ui, "perm-ax", S(STR_PERM_AX), &(kit_setting_opts){ .description = S(STR_PERM_AX_DESC) });
                    status(ui, A.inject_ok ? S(STR_ALLOWED) : S(STR_NOT_ALLOWED), A.inject_ok ? 1 : 2);
                    if (!A.inject_ok && kit_button(ui, "perm-ax-go", S(STR_OPEN_SETTINGS), KIT_BUTTON_NEUTRAL, true)) {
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
    yr_snprintf(who, sizeof who, "%s", A.prompt_who);
    uv_mutex_unlock(&A.prompt_lock);
    if (!open) { A.ask_shown = false; return; }
    double now = cui_time(ui);
    if (!A.ask_shown) {   /* (decisions A3: see, control and sound ticked; the clipboard and files only when ticked here) */
        A.ask_shown = true;
        A.ask_since = now;
        A.ask_perms = YR_PERM_VIEW | YR_PERM_CONTROL | YR_PERM_AUDIO;
    }
    int left = PROMPT_S - (int)(now - A.ask_since);
    if (left < 0) left = 0;
    cui_request_wakeup(ui, 0.5f);
    bool show = true;
    static const struct { unsigned bit; str_id label; } boxes[] = {
        { YR_PERM_CONTROL, STR_PERM_CONTROL }, { YR_PERM_CLIP, STR_PERM_CLIP }, { YR_PERM_FILE, STR_PERM_FILE }, { YR_PERM_AUDIO, STR_PERM_AUDIO },
    };
    int answered = 0;   /* 1 allowed, 2 refused */
    kit_dialog(ui, S(STR_ASK_TITLE), &show, .width = 420, .description = who) {
        cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER) {
            icon(ui, "ask-eye", CUI_ICON_EYE);
            kit_text(ui, S(STR_PERM_VIEW), .medium = true);
            kit_text(ui, S(STR_PERM_VIEW_NOTE), .tone = KIT_TONE_DIM, .small = true);
        }
        for (size_t i = 0; i < sizeof boxes / sizeof boxes[0]; i++) {
            bool on = (A.ask_perms & boxes[i].bit) != 0;
            char id[16];
            yr_snprintf(id, sizeof id, "ask-%u", boxes[i].bit);
            if (kit_checkbox(ui, id, S(boxes[i].label), &on)) A.ask_perms = on ? A.ask_perms | boxes[i].bit : A.ask_perms & ~boxes[i].bit;
        }
        kit_dialog_footer(ui) {
            char cd[64];
            yr_snprintf(cd, sizeof cd, S(STR_ASK_COUNTDOWN), left);
            cui_box(ui, .width = CUI_FILL) kit_text(ui, cd, .tone = KIT_TONE_DIM, .small = true);
            if (kit_button(ui, "ask-refuse", S(STR_REFUSE), KIT_BUTTON_NEUTRAL, true)) answered = 2;
            if (kit_button(ui, "ask-allow", S(STR_ALLOW_SEL), KIT_BUTTON_PRIMARY, true)) answered = 1;
        }
    }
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
        yr_snprintf(name, sizeof name, "%s", c->name);
        uv_mutex_unlock(&A.prompt_lock);
        yr_recent_touch(&A.recent, name, c->target, (int64_t)time(NULL), st.path);
        app_recent_save();
    }
}

void app_window(cui_ctx *ui, float w, float h) {
    const yc_palette *p = ui_pal();
    recent_note();
    if (A.page == PAGE_CONN && (A.front < 0 || !A.conns[A.front].used)) A.page = PAGE_HOME;
    if (cui_shortcut(ui, CUI_MOD_PRIMARY | CUI_MOD_SHIFT, CUI_KEY_S)) A.sidebar = !A.sidebar;
    if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_N)) { A.page = PAGE_HOME; cui_request_component_focus(ui, cui_make_id(ui, "target")); }
    float k = kit_fold_progress(ui, "sidebar", A.sidebar);
    float total = w - 2 * UI_MARGIN;
    cui_box(ui, .width = CUI_PX(w), .height = CUI_PX(h), .bg = ui_c(p->frame_bg), .pad = UI_MARGIN) {
        ui_split_begin(ui, &(ui_split_opts){ .box = { .id = "frame", .width = CUI_FILL, .height = CUI_FILL }, .sized_first = true, .total = total,
                                             .size = SIDE_W, .k = k, .div = UI_DIV_GAP, .gap = UI_GAP,
                                             .side = { .id = "side-card", .bg = ui_c(p->sidebar_bg), .radius = UI_RADIUS_ISLAND },
                                             .other = { .id = "page-card", .bg = ui_c(p->editor_bg), .radius = UI_RADIUS_ISLAND, .clip = true },
                                             .other_fill = true }, NULL);
        if (ui_split_part(ui, 0)) { sidebar(ui); ui_split_part_end(ui); }
        if (ui_split_part(ui, 1)) {
            float pw = total - (A.sidebar ? SIDE_W + UI_GAP : 0) * k;
            cui_column(ui, .width = CUI_FILL, .height = CUI_FILL) {
                if (A.page == PAGE_CONN) conn_page(ui, pw, h - 2 * UI_MARGIN);
                else {
                    if (!A.sidebar) {   /* (the way back to the sidebar, where the toolbar would have it) */
                        cui_row(ui, .width = CUI_FILL, .height = CUI_PX(BAR_H), .align = CUI_ALIGN_CENTER, .pad_left = 8) {
#ifdef __APPLE__
                            cui_gap(ui, 68);
#endif
                            if (kit_icon_button(ui, CUI_ICON_PANEL_LEFT, S(STR_SHOW_SIDEBAR))) A.sidebar = true;
                            cui_canvas_result r = cui_canvas(ui, "page-drag", CUI_FILL, CUI_FILL, NULL, NULL, 0);
                            if (r.pressed) cui_app_drag_window(NULL);
                        }
                    }
                    if (A.page == PAGE_ME) me_page(ui);
                    else home_page(ui);
                }
            }
            ui_split_part_end(ui);
        }
        ui_split_end(ui);
    }
    prompt(ui);
}
