/* yremote-lab capcheck [--seconds N] [--fps F]: the capture's pace on this machine's main display (plans/09 S4). A small
 * window on top changes its colour once a composition (DwmFlush: one change a display refresh), the display is captured
 * (os/capture.h) and the intervals between its pictures measured: pictures a second, p50 / p99 / max, and how many
 * came later than one and a half refreshes. Run it in the person's session (Windows: a scheduled task, /it). */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/capture.h"
#include "yremote/os/time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#include <uv.h>

#define CC_N 20000
static uint64_t cc_t[CC_N];
static int cc_n;
static uv_mutex_t cc_lock;
static int cc_colour;

static void cc_pic(void *u, void *image, uint64_t t) {
    (void)u; (void)image;
    uv_mutex_lock(&cc_lock);
    if (cc_n < CC_N) cc_t[cc_n++] = t;
    uv_mutex_unlock(&cc_lock);
}

static LRESULT CALLBACK cc_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        HBRUSH b = CreateSolidBrush(RGB((cc_colour * 37) & 255, (cc_colour * 91) & 255, (cc_colour * 53) & 255));
        FillRect(dc, &ps.rcPaint, b);
        DeleteObject(b);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static int cc_cmp(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

int lab_capcheck(const lab_opts *o) {
    uv_mutex_init(&cc_lock);
    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = cc_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"yremote-capcheck";
    RegisterClassW(&wc);
    HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"yremote capcheck", WS_POPUP | WS_VISIBLE,
                             40, 40, 240, 240, NULL, NULL, wc.hInstance, NULL);
    if (!w) { fprintf(stderr, "capcheck: no window\n"); return 2; }
    DEVMODEW dm = { 0 };
    dm.dmSize = sizeof dm;
    int hz = EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &dm) ? (int)dm.dmDisplayFrequency : 60;
    char err[200] = "";
    uint16_t cw = 0, ch = 0;
    yr_capture *c = yr_capture_start(0, 0, 0, (uint16_t)(o->fps ? o->fps : 60), cc_pic, NULL, NULL, &cw, &ch, err, sizeof err);
    if (!c) { fprintf(stderr, "capcheck: capture: %s\n", err); return 2; }
    int secs = o->seconds ? o->seconds : 10;
    uint64_t t0 = yr_now_us(), from = 0;
    while (yr_now_us() - t0 < (uint64_t)secs * 1000000u) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        DwmFlush();   /* (the next composition: one colour a refresh) */
        cc_colour++;
        InvalidateRect(w, NULL, FALSE);
        UpdateWindow(w);
        if (!from && yr_now_us() - t0 > 1000000u) {   /* (the first second: the capture's start) */
            uv_mutex_lock(&cc_lock);
            from = (uint64_t)cc_n + 1;
            uv_mutex_unlock(&cc_lock);
        }
    }
    yr_capture_stop(c);
    DestroyWindow(w);
    int k = 0;
    double *iv = yb_malloc(sizeof(double) * CC_N);
    for (int i = (int)from; i < cc_n; i++) iv[k++] = (double)(cc_t[i] - cc_t[i - 1]) / 1000.0;
    if (k < 2) { printf("capcheck: %d pictures only\n", cc_n); free(iv); return 1; }
    double span = (double)(cc_t[cc_n - 1] - cc_t[from - 1]) / 1e6;
    int late = 0;
    for (int i = 0; i < k; i++) late += iv[i] > 1500.0 / hz;
    qsort(iv, (size_t)k, sizeof iv[0], cc_cmp);
    printf("capcheck: display %d Hz, capture %ux%u at most %d fps: %.1f pictures a second; interval p50 %.2f p99 %.2f max %.2f ms; "
           "%d of %d later than 1.5 refreshes\n",
           hz, cw, ch, o->fps ? o->fps : 60, k / span, iv[k / 2], iv[(int)(k * 0.99)], iv[k - 1], late, k);
    free(iv);
    return 0;
}
#else
int lab_capcheck(const lab_opts *o) { (void)o; fprintf(stderr, "capcheck: Windows only\n"); return 2; }
#endif
