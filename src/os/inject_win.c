#include "os/inject.h"
#include "os/capture.h"
#include "base/keys.h"
#include "os/win_util.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string.h>

/* SendInput (input.md "注入"). Keys as scan codes (KEYEVENTF_SCANCODE), from the HID usage; the host's own layout
 * reads them. The keys and buttons this process pressed and did not release, for yr_inject_release_all */
static uint8_t keys_down[256];
static bool buttons_down[6];

bool yr_inject_allowed(bool ask) { (void)ask; return true; }   /* (no permission on Windows; UIPI: not above our level) */

typedef struct { int index, at; RECT r; } mon_find;
static BOOL CALLBACK mon_cb(HMONITOR m, HDC dc, LPRECT r, LPARAM lp) {
    (void)m; (void)dc;
    mon_find *f = (mon_find *)lp;
    if (f->at++ == f->index) { f->r = *r; return FALSE; }
    return TRUE;
}

/* a point over the display (0..65535) as SendInput's absolute coordinates over the whole virtual desktop */
/* the process aware of each monitor's DPI (once): DXGI's display rectangles are in pixels, and GetSystemMetrics must be
 * too, or a scaled display's points land elsewhere (the window's process already is: CUI sets it; the session process
 * is not otherwise) */
static void dpi_aware_once(void) {
    static LONG done;
    if (InterlockedExchange(&done, 1)) return;
    typedef BOOL(WINAPI * set_ctx_fn)(HANDLE);
    HMODULE u = GetModuleHandleA("user32.dll");
    set_ctx_fn f = u ? (set_ctx_fn)(void *)GetProcAddress(u, "SetProcessDpiAwarenessContext") : NULL;
    if (f) f((HANDLE)-4);   /* (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2; refused when it is set already: fine) */
}

static bool to_abs(int display, uint16_t x, uint16_t y, LONG *ax, LONG *ay) {
    dpi_aware_once();
    mon_find f = { display, 0, { 0, 0, 0, 0 } };
    int32_t dx, dy;
    uint16_t dw, dh;
    if (yr_capture_display_rect(display, &dx, &dy, &dw, &dh)) {   /* (the capture's order: the viewer's index means it) */
        f.r.left = dx; f.r.top = dy; f.r.right = dx + dw; f.r.bottom = dy + dh;
        f.at = display + 1;
    } else EnumDisplayMonitors(NULL, NULL, mon_cb, (LPARAM)&f);
    if (f.at <= display) return false;
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 1 || vh <= 1) return false;
    double px = f.r.left + (double)x * (f.r.right - f.r.left - 1) / 65535.0;
    double py = f.r.top + (double)y * (f.r.bottom - f.r.top - 1) / 65535.0;
    *ax = (LONG)((px - vx) * 65535.0 / (vw - 1));
    *ay = (LONG)((py - vy) * 65535.0 / (vh - 1));
    return true;
}

/* HID usage -> PS/2 set 1 scan code (extended keys with 0xE0 in the high byte) */
static int scan_from_hid(uint16_t u) {
    static const uint16_t letters[26] = { 0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                          0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c };
    if (u >= 0x04 && u <= 0x1d) return letters[u - 0x04];
    if (u >= 0x1e && u <= 0x26) return 0x02 + (u - 0x1e);                     /* 1..9 */
    static const struct { uint16_t u; uint16_t s; } t[] = {
        { 0x27, 0x0b }, { 0x28, 0x1c }, { 0x29, 0x01 }, { 0x2a, 0x0e }, { 0x2b, 0x0f }, { 0x2c, 0x39 }, { 0x2d, 0x0c },
        { 0x2e, 0x0d }, { 0x2f, 0x1a }, { 0x30, 0x1b }, { 0x31, 0x2b }, { 0x33, 0x27 }, { 0x34, 0x28 }, { 0x35, 0x29 },
        { 0x36, 0x33 }, { 0x37, 0x34 }, { 0x38, 0x35 }, { 0x39, 0x3a },
        { 0x3a, 0x3b }, { 0x3b, 0x3c }, { 0x3c, 0x3d }, { 0x3d, 0x3e }, { 0x3e, 0x3f }, { 0x3f, 0x40 }, { 0x40, 0x41 },
        { 0x41, 0x42 }, { 0x42, 0x43 }, { 0x43, 0x44 }, { 0x44, 0x57 }, { 0x45, 0x58 },
        { 0x49, 0xe052 }, { 0x4a, 0xe047 }, { 0x4b, 0xe049 }, { 0x4c, 0xe053 }, { 0x4d, 0xe04f }, { 0x4e, 0xe051 },
        { 0x4f, 0xe04d }, { 0x50, 0xe04b }, { 0x51, 0xe050 }, { 0x52, 0xe048 },
        { 0x53, 0x45 }, { 0x54, 0xe035 }, { 0x55, 0x37 }, { 0x56, 0x4a }, { 0x57, 0x4e }, { 0x58, 0xe01c }, { 0x59, 0x4f },
        { 0x5a, 0x50 }, { 0x5b, 0x51 }, { 0x5c, 0x4b }, { 0x5d, 0x4c }, { 0x5e, 0x4d }, { 0x5f, 0x47 }, { 0x60, 0x48 },
        { 0x61, 0x49 }, { 0x62, 0x52 }, { 0x63, 0x53 }, { 0x64, 0x56 }, { 0x65, 0xe05d },
        { 0xe0, 0x1d }, { 0xe1, 0x2a }, { 0xe2, 0x38 }, { 0xe3, 0xe05b }, { 0xe4, 0xe01d }, { 0xe5, 0x36 }, { 0xe6, 0xe038 },
        { 0xe7, 0xe05c },
    };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i].u == u) return t[i].s;
    return -1;
}

static int send1(INPUT *in) { return SendInput(1, in, sizeof *in) == 1 ? 0 : -1; }


int yr_inject(const yr_inj *e) {
    yr_win_follow_input_desktop();   /* (the logon screen, UAC: the input goes where the person would type) */
    INPUT in;
    memset(&in, 0, sizeof in);
    switch (e->kind) {
    case YR_INJ_MOVE: {
        LONG ax, ay;
        if (!to_abs(e->display, e->x, e->y, &ax, &ay)) return -1;
        in.type = INPUT_MOUSE;
        in.mi.dx = ax;
        in.mi.dy = ay;
        in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
        return send1(&in);
    }
    case YR_INJ_BUTTON: {
        static const DWORD downs[6] = { 0, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN, MOUSEEVENTF_XDOWN, MOUSEEVENTF_XDOWN };
        static const DWORD ups[6] = { 0, MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP, MOUSEEVENTF_XUP, MOUSEEVENTF_XUP };
        if (e->button < 1 || e->button > 5) return -1;
        buttons_down[e->button] = e->down;
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = e->down ? downs[e->button] : ups[e->button];
        if (e->button >= 4) in.mi.mouseData = e->button == 4 ? XBUTTON1 : XBUTTON2;
        return send1(&in);
    }
    case YR_INJ_WHEEL: {
        int r = 0;
        in.type = INPUT_MOUSE;
        /* (precise pixels from a trackpad: about 4 pixels to a 1/30 notch) */
        int32_t dy = e->precise ? e->dy * 120 / 40 : e->dy, dx = e->precise ? e->dx * 120 / 40 : e->dx;
        if (dy) { in.mi.dwFlags = MOUSEEVENTF_WHEEL; in.mi.mouseData = (DWORD)dy; r |= send1(&in); }
        if (dx) { in.mi.dwFlags = MOUSEEVENTF_HWHEEL; in.mi.mouseData = (DWORD)dx; r |= send1(&in); }
        return r;
    }
    case YR_INJ_KEY: {
        int sc = scan_from_hid(e->usage);
        if (sc < 0) return -1;
        keys_down[e->usage & 255] = e->down;
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = (WORD)(sc & 0xff);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | (sc > 0xff ? KEYEVENTF_EXTENDEDKEY : 0) | (e->down ? 0 : KEYEVENTF_KEYUP);
        return send1(&in);
    }
    case YR_INJ_TEXT: {
        wchar_t w[512];
        int n = MultiByteToWideChar(CP_UTF8, 0, e->text, e->len, w, 512);
        for (int i = 0; i < n; i++) {
            INPUT k[2];
            memset(k, 0, sizeof k);
            k[0].type = k[1].type = INPUT_KEYBOARD;
            k[0].ki.wScan = k[1].ki.wScan = w[i];
            k[0].ki.dwFlags = KEYEVENTF_UNICODE;
            k[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
            SendInput(2, k, sizeof k[0]);
        }
        return 0;
    }
    }
    return -1;
}

void yr_inject_release_all(void) {
    for (int u = 0; u < 256; u++)
        if (keys_down[u]) { yr_inj e = { YR_INJ_KEY, 0, 0, 0, 0, false, 0, 0, false, (uint16_t)u, NULL, 0 }; yr_inject(&e); }
    for (int b = 1; b <= 5; b++)
        if (buttons_down[b]) { yr_inj e = { YR_INJ_BUTTON, 0, 0, 0, b, false, 0, 0, false, 0, NULL, 0 }; yr_inject(&e); }
}
