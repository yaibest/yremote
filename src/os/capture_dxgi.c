/* DXGI Desktop Duplication (Windows): a display's pictures as BGRA D3D11 textures on video_mf.c's device, only when
 * something changed, without the pointer (Duplication reports it apart; the viewer draws its own, input.md).
 *
 * One thread a capture: AcquireNextFrame waits up to a frame time; a changed frame is copied into one of three textures
 * of our own (the duplication's surface is lent only until ReleaseFrame) and handed to fn. Pictures are the display's
 * size: scaling down to max_h is not done here yet (the encoder takes the size it gets). Access lost (a mode change,
 * the secure desktop, a full-screen exclusive app) re-creates the duplication; DXGI_ERROR_ACCESS_DENIED on the secure
 * desktop needs the session process on Winlogon's desktop (host.md, batch 5). */
#define COBJMACROS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>

#include "os/capture.h"
#include "os/video_win.h"
#include "os/win_util.h"
#include "os/time.h"
#include "base/util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* what failed, on stderr: the first few (a lost duplication repeats every 50 ms), all with YR_MF_DEBUG=1 */
static void cap_hr(const char *what, HRESULT hr) {
    static int on = -1, n;
    if (on < 0) on = getenv("YR_MF_DEBUG") != NULL;
    if (on || n++ < 8) fprintf(stderr, "dxgi: %s: %#lx\n", what, (unsigned long)hr);
}

/* the outputs of the device's adapter, in order; out[i] gets a reference */
static int outputs(IDXGIOutput **out, int max) {
    ID3D11Device *dev = yr_win_device();
    if (!dev) return 0;
    IDXGIDevice *dd = NULL;
    IDXGIAdapter *ad = NULL;
    int n = 0;
    if (SUCCEEDED(ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice, (void **)&dd)) && SUCCEEDED(IDXGIDevice_GetAdapter(dd, &ad))) {
        for (UINT i = 0; n < max; i++) {
            IDXGIOutput *o = NULL;
            if (IDXGIAdapter_EnumOutputs(ad, i, &o) == DXGI_ERROR_NOT_FOUND) break;
            DXGI_OUTPUT_DESC d;
            if (o && SUCCEEDED(IDXGIOutput_GetDesc(o, &d)) && d.AttachedToDesktop) out[n++] = o;
            else if (o) IDXGIOutput_Release(o);
        }
    }
    if (ad) IDXGIAdapter_Release(ad);
    if (dd) IDXGIDevice_Release(dd);
    return n;
}

int yr_capture_displays(yr_capture_display *out, int max) {
    IDXGIOutput *os[YR_CAPTURE_DISPLAYS];
    int n = outputs(os, max < YR_CAPTURE_DISPLAYS ? max : YR_CAPTURE_DISPLAYS);
    for (int i = 0; i < n; i++) {
        DXGI_OUTPUT_DESC d;
        IDXGIOutput_GetDesc(os[i], &d);
        RECT r = d.DesktopCoordinates;
        UINT dpi_x = 96;
        HDC dc = GetDC(NULL);
        if (dc) { dpi_x = (UINT)GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(NULL, dc); }
        memset(&out[i], 0, sizeof out[i]);
        out[i].id = (uint32_t)(uintptr_t)d.Monitor;
        out[i].x = r.left;
        out[i].y = r.top;
        out[i].w = (uint16_t)(r.right - r.left);
        out[i].h = (uint16_t)(r.bottom - r.top);
        out[i].scale = dpi_x / 96.0f;
        out[i].main = r.left == 0 && r.top == 0;
        IDXGIOutput_Release(os[i]);
    }
    return n;
}

#define CAP_TEX 3
/* a still screen sends nothing: the last picture is handed out again after this long, so a viewer that joined or lost
 * a frame gets its key frame or refresh (the engine encodes it as it would a new one) */
#define REPEAT_US 500000u
#define REFINE_US 300000u   /* the still picture once more this soon (P1: the frame a scroll stopped on, made sharp) */

struct yr_capture {
    int index;
    uint16_t fps;
    yr_capture_fn fn;
    void *u;
    HANDLE thread;
    volatile LONG stop;
    IDXGIOutputDuplication *dup;
    yr_win_image img[CAP_TEX];
    int next;
    int w, h;
    bool fresh;                  /* the duplication was just opened */
    int quiet;                   /* waits in a row with nothing */
    int last;                    /* the texture handed out last (-1 none), and when */
    uint64_t last_t;
    bool refined;                /* the still picture given again once (REFINE_US) */
};

static bool dup_open(yr_capture *c) {
    IDXGIOutput *os[YR_CAPTURE_DISPLAYS];
    int n = outputs(os, YR_CAPTURE_DISPLAYS);
    bool ok = false;
    if (c->index < n) {
        IDXGIOutput1 *o1 = NULL;
        if (SUCCEEDED(IDXGIOutput_QueryInterface(os[c->index], &IID_IDXGIOutput1, (void **)&o1))) {
            HRESULT hr = IDXGIOutput1_DuplicateOutput(o1, (IUnknown *)yr_win_device(), &c->dup);
            ok = SUCCEEDED(hr);
            if (!ok) cap_hr("DuplicateOutput", hr);
            IDXGIOutput1_Release(o1);
        }
        if (ok) {
            HDESK dk = GetThreadDesktop(GetCurrentThreadId());
            char nm[64] = "?";
            DWORD nn;
            if (dk) GetUserObjectInformationA(dk, UOI_NAME, nm, sizeof nm, &nn);
            static int told;
            if (told++ < 8) fprintf(stderr, "dxgi: duplicating display %d on the desktop %s\n", c->index, nm);
            DXGI_OUTDUPL_DESC dd;
            IDXGIOutputDuplication_GetDesc(c->dup, &dd);
            c->fresh = true;
            c->w = (int)dd.ModeDesc.Width;
            c->h = (int)dd.ModeDesc.Height;
        }
    }
    for (int i = 0; i < n; i++) IDXGIOutput_Release(os[i]);
    return ok;
}

static void dup_close(yr_capture *c) {
    if (c->dup) IDXGIOutputDuplication_Release(c->dup);
    c->dup = NULL;
}

static bool textures(yr_capture *c) {
    for (int i = 0; i < CAP_TEX; i++) {
        if (c->img[i].tex && c->img[i].w == c->w && c->img[i].h == c->h) continue;
        if (c->img[i].tex) ID3D11Texture2D_Release(c->img[i].tex);
        D3D11_TEXTURE2D_DESC d;
        memset(&d, 0, sizeof d);
        d.Width = (UINT)c->w;
        d.Height = (UINT)c->h;
        d.MipLevels = 1;
        d.ArraySize = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        c->img[i].tex = NULL;
        if (FAILED(ID3D11Device_CreateTexture2D(yr_win_device(), &d, NULL, &c->img[i].tex))) return false;
        c->img[i].w = c->w;
        c->img[i].h = c->h;
    }
    return true;
}

static DWORD WINAPI cap_thread(LPVOID p) {
    yr_capture *c = p;
    UINT wait = 1000 / (c->fps ? c->fps : 60);
    while (!c->stop) {
        if (!c->dup) {
            /* (the desktop that takes input: after the logon screen or UAC took over, the duplication was lost) */
            yr_win_follow_input_desktop();
            if (!dup_open(c) || !textures(c)) { Sleep(200); continue; }
            c->last = -1;   /* (the textures may have been made anew) */
        }
        DXGI_OUTDUPL_FRAME_INFO fi;
        IDXGIResource *res = NULL;
        HRESULT hr = IDXGIOutputDuplication_AcquireNextFrame(c->dup, wait, &fi, &res);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
            /* (nothing changed; long quiet with no first picture yet: said, the display may be off) */
            if (++c->quiet == 5000 / (int)wait && c->fresh) cap_hr("no picture in 5 s (the display off, or locked?)", hr);
            uint64_t now = yr_now_us();
            bool refine = c->last >= 0 && !c->refined && now - c->last_t >= REFINE_US;
            if (refine || (c->last >= 0 && now - c->last_t >= REPEAT_US)) {   /* (a still screen: the last picture again) */
                c->refined = true;
                c->last_t = now;
                c->fn(c->u, &c->img[c->last], now);
            }
            continue;
        }
        c->quiet = 0;
        if (FAILED(hr)) { cap_hr("AcquireNextFrame", hr); dup_close(c); Sleep(50); continue; }   /* (access lost: open again) */
        uint64_t t = yr_now_us();
        /* (the first acquire after opening holds the whole desktop even when it reports only the pointer: the viewer's
         * first key frame on a still screen) */
        bool changed = c->fresh || fi.LastPresentTime.QuadPart != 0 || fi.AccumulatedFrames > 0;
        c->fresh = false;
        if (changed) {
            ID3D11Texture2D *src = NULL;
            if (SUCCEEDED(IDXGIResource_QueryInterface(res, &IID_ID3D11Texture2D, (void **)&src))) {
                yr_win_image *im = &c->img[c->next];
                c->last = c->next;
                c->last_t = t;
                c->refined = false;
                c->next = (c->next + 1) % CAP_TEX;
                yr_win_lock();
                ID3D11DeviceContext_CopyResource(yr_win_context(), (ID3D11Resource *)im->tex, (ID3D11Resource *)src);
                yr_win_unlock();
                ID3D11Texture2D_Release(src);
                IDXGIResource_Release(res);
                IDXGIOutputDuplication_ReleaseFrame(c->dup);
                c->fn(c->u, im, t);
                continue;
            }
        }
        if (res) IDXGIResource_Release(res);
        IDXGIOutputDuplication_ReleaseFrame(c->dup);
    }
    return 0;
}

yr_capture *yr_capture_start(int index, uint16_t max_w, uint16_t max_h, uint16_t fps, yr_capture_fn fn, void *u, uint16_t *w, uint16_t *h,
                             char *err, size_t errcap) {
    (void)max_w; (void)max_h;   /* (not scaled here yet: the display's own size; docs/blockers.md) */
    if (!yr_win_device()) { yr_snprintf(err, errcap, "no D3D11 device"); return NULL; }
    yr_win_follow_input_desktop();
    yr_capture *c = yr_calloc(1, sizeof *c);
    c->index = index;
    c->last = -1;
    c->fps = fps;
    c->fn = fn;
    c->u = u;
    if (!dup_open(c)) { yr_snprintf(err, errcap, "DuplicateOutput failed for display %d", index); free(c); return NULL; }
    if (!textures(c)) { yr_snprintf(err, errcap, "no capture textures"); dup_close(c); free(c); return NULL; }
    *w = (uint16_t)c->w;
    *h = (uint16_t)c->h;
    c->thread = CreateThread(NULL, 0, cap_thread, c, 0, NULL);
    if (!c->thread) { yr_snprintf(err, errcap, "no capture thread"); yr_capture_stop(c); return NULL; }
    return c;
}

/* (DXGI's duplication gives the display's own size: no scaling here yet) */
int yr_capture_resize(yr_capture *c, uint16_t max_w, uint16_t max_h, uint16_t *w, uint16_t *h) {
    (void)c; (void)max_w; (void)max_h; (void)w; (void)h;
    return -1;
}

void yr_capture_stop(yr_capture *c) {
    if (!c) return;
    InterlockedExchange(&c->stop, 1);
    if (c->thread) { WaitForSingleObject(c->thread, 5000); CloseHandle(c->thread); }
    dup_close(c);
    for (int i = 0; i < CAP_TEX; i++) if (c->img[i].tex) ID3D11Texture2D_Release(c->img[i].tex);
    free(c);
}

bool yr_capture_allowed(bool ask) { (void)ask; return true; }   /* (Desktop Duplication needs no permission) */

/* (os/capture.h) a display's rectangle on the desktop by its index in yr_capture_displays: what the injection maps a
 * viewer's point by (inject_win.c), so the picture and the input count the displays the same way. The list kept a
 * second (each pointer move asks) */
bool yr_capture_display_rect(int index, int32_t *x, int32_t *y, uint16_t *w, uint16_t *h) {
    static yr_capture_display list[YR_CAPTURE_DISPLAYS];
    static int n;
    static ULONGLONG at;
    static SRWLOCK lk = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&lk);
    ULONGLONG now = GetTickCount64();
    if (!at || now - at > 1000) { n = yr_capture_displays(list, YR_CAPTURE_DISPLAYS); at = now; }
    bool ok = index >= 0 && index < n;
    if (ok) { *x = list[index].x; *y = list[index].y; *w = list[index].w; *h = list[index].h; }
    ReleaseSRWLockExclusive(&lk);
    return ok;
}
