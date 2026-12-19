/* YRemote's tray icon (cuikit/tray.h, beside the window): this computer's state at a glance and the few things done
 * without the window. Closing the window leaves YRemote here (it can still be connected to); "Quit" ends it. The menu
 * is built when it opens; the icon gets a dot while someone is connected to this computer. YREMOTE_NO_TRAY: none. */
#include "app/app.h"
#include "base/util.h"
#include "os/time.h"
#include "ui/strings.h"

#include <cuikit/tray.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const unsigned char yr_tray_template[], yr_tray_color[];   /* tray_icon.c (tools/gen-icons.py) */

enum { TR_OPEN = 1, TR_QUIT, TR_HOSTING, TR_COPY_CODE, TR_COPY_NUMBER, TR_NEW_CODE, TR_DROP_ALL };

static struct {
    bool on;          /* the icon is there: closing the window hides it */
    bool quit;        /* "Quit" chosen: the loop ends */
    int state;
} T;

static void tray_number_text(uint64_t n, char *out, size_t cap) {   /* (as the card: groups of three) */
    char d[24];
    yr_snprintf(d, sizeof d, "%llu", (unsigned long long)n);
    size_t len = strlen(d), o = 0;
    for (size_t i = 0; i < len && o + 2 < cap; i++) {
        if (i && (len - i) % 3 == 0) out[o++] = ' ';
        out[o++] = d[i];
    }
    out[o] = 0;
}

static void tray_opened(void) {
    uv_mutex_lock(&A.prompt_lock);
    uint64_t num = A.W.number;
    bool online = A.W.online;
    char code[160];
    yr_snprintf(code, sizeof code, "%s", A.W.code);
    int viewers = A.viewers;
    uv_mutex_unlock(&A.prompt_lock);
    bool on_platform = A.plat_has_cred && (A.by_service || A.hosting);
    int conns = 0;
    for (int i = 0; i < CONNS_MAX; i++) conns += A.conns[i].used;
    static char l_head[200], l_num[80], l_code[220], l_view[96], l_conns[96];
    kit_tray_item rows[16];
    int n = 0;
#define ROW(...) do { if (n < (int)(sizeof rows / sizeof rows[0])) rows[n++] = (kit_tray_item){ __VA_ARGS__ }; } while (0)
    yr_snprintf(l_head, sizeof l_head, S(STR_ME_TITLE), A.name);
    ROW(.label = l_head);
    if (on_platform && num) {
        char nt[32];
        tray_number_text(num, nt, sizeof nt);
        yr_snprintf(l_num, sizeof l_num, S(STR_TRAY_NUMBER), nt);
        ROW(.label = l_num, .detail = online ? NULL : S(STR_PLAT_OFFLINE), .child = true);
        ROW(.label = S(STR_TRAY_COPY_NUMBER), .id = TR_COPY_NUMBER, .child = true);
        if (code[0]) {
            yr_snprintf(l_code, sizeof l_code, S(STR_TRAY_CODE), code);
            ROW(.label = l_code, .id = TR_COPY_CODE, .child = true);
        }
        ROW(.label = S(STR_NEW_CODE), .id = TR_NEW_CODE, .child = true);
    } else if (!A.by_service && !A.hosting) {
        ROW(.label = S(STR_OFF_LINE), .child = true);
    } else if (A.by_service) {
        ROW(.label = S(STR_BY_SERVICE_SHORT), .child = true);
    }
    if (viewers) {
        yr_snprintf(l_view, sizeof l_view, S(STR_VIEWERS_N), viewers);
        ROW(.label = l_view, .child = true);
        if (!A.by_service) ROW(.label = S(STR_DISCONNECT_ALL), .id = TR_DROP_ALL, .child = true);
    }
    if (!A.by_service) {
        ROW(.separator = true);
        ROW(.label = S(STR_HOSTING), .id = TR_HOSTING, .checked = A.hosting);
    }
    if (conns) {
        ROW(.separator = true);
        yr_snprintf(l_conns, sizeof l_conns, S(STR_TRAY_CONNS_N), conns);
        ROW(.label = l_conns);
    }
    ROW(.separator = true);
    ROW(.label = S(STR_TRAY_OPEN), .id = TR_OPEN);
    ROW(.label = S(STR_TRAY_QUIT), .id = TR_QUIT);
#undef ROW
    kit_tray_menu(rows, n);
}

static void tray_clicked(int id) {
    uv_mutex_lock(&A.prompt_lock);
    uint64_t num = A.W.number;
    char code[160];
    yr_snprintf(code, sizeof code, "%s", A.W.code);
    int viewers = A.viewers;
    uv_mutex_unlock(&A.prompt_lock);
    switch (id) {
    case TR_OPEN: cui_app_activate(A.app); break;
    case TR_QUIT: {
        int conns = 0;
        for (int i = 0; i < CONNS_MAX; i++) conns += A.conns[i].used;
        if ((conns || viewers) && !kit_tray_confirm(S(STR_TRAY_QUIT_ASK), S(STR_TRAY_QUIT_BODY), S(STR_TRAY_QUIT_OK), S(STR_CANCEL))) break;
        T.quit = true;
        cui_app_quit(A.app);
        break;
    }
    case TR_HOSTING: if (!A.by_service) app_hosting_set(!A.hosting); break;
    case TR_COPY_CODE: if (code[0]) app_copy_text(code); break;
    case TR_COPY_NUMBER:
        if (num) {
            char raw[24];
            yr_snprintf(raw, sizeof raw, "%llu", (unsigned long long)num);
            app_copy_text(raw);
        }
        break;
    case TR_NEW_CODE: app_code_renew(); break;
    case TR_DROP_ALL: if (A.hosting) { app_hosting_set(false); app_hosting_set(true); } break;
    default: break;
    }
}

void app_tray_init(void) {
    if (getenv("YREMOTE_NO_TRAY") || getenv("YREMOTE_SHOT") || !kit_tray_available()) return;
#ifdef __APPLE__
    const unsigned char *px = yr_tray_template;   /* (drawn in the menu bar's color) */
    bool tmpl = true;
#else
    const unsigned char *px = yr_tray_color;
    bool tmpl = false;
#endif
    T.on = kit_tray_init(&(kit_tray_desc){ .rgba = px, .w = 36, .h = 36, .template_image = tmpl, .tip = S(STR_TRAY_TIP),
                                           .clicked = tray_clicked, .opened = tray_opened });
    if (T.on) tray_opened();
}

/* tests: YREMOTE_TRAY_TEST=1: the window closed at 2 s (YRemote goes on in the tray), the menu's "Open" at 4 s, its
 * "Quit" at 6 s; each step said on stderr ("tray-test: ...") */
static void tray_test(void) {
    static uint64_t t0;
    static int step;
    if (!getenv("YREMOTE_TRAY_TEST")) return;
    uint64_t now = yr_now_us();
    if (!t0) t0 = now;
    double s = (double)(now - t0) / 1e6;
    if (step == 0 && s > 2) { step++; fprintf(stderr, "tray-test: close\n"); cui_app_quit(A.app); }
    else if (step == 1 && s > 4) { step++; tray_opened(); fprintf(stderr, "tray-test: open (still running)\n"); tray_clicked(TR_OPEN); }
    else if (step == 2 && s > 6) { step++; fprintf(stderr, "tray-test: quit\n"); tray_clicked(TR_QUIT); }
}

/* each frame: the dot while someone is connected here */
void app_tray_frame(void) {
    if (!T.on) return;
    tray_test();
    uv_mutex_lock(&A.prompt_lock);
    int viewers = A.viewers;
    uv_mutex_unlock(&A.prompt_lock);
    int st = viewers ? KIT_TRAY_DOT : KIT_TRAY_PLAIN;
    if (st != T.state) { T.state = st; kit_tray_state(st); }
}

/* the window was closed: true when YRemote goes on in the tray (the window hidden) */
bool app_tray_keep(void) {
    if (!T.on || T.quit || cui_app_quit_asked(A.app)) return false;
    cui_app_keep_running(A.app);
    cui_app_hide(A.app);
    if (getenv("YREMOTE_TRAY_TEST")) fprintf(stderr, "tray-test: hidden, in the tray\n");
    return true;
}

void app_tray_close(void) {
    if (T.on) kit_tray_close();
    T.on = false;
}
