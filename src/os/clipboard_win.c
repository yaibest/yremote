#include "os/clipboard.h"
#include "os/win_util.h"
#include "base/util.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string.h>

int64_t yr_clip_count(void) { return (int64_t)GetClipboardSequenceNumber(); }

int yr_clip_text(char *out, size_t cap) {
    /* (a password manager's "do not monitor" format: not read, input.md) */
    UINT skip = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    if (!OpenClipboard(NULL)) return -1;
    int r = -1;
    if (!IsClipboardFormatAvailable(skip)) {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        const wchar_t *w = h ? (const wchar_t *)GlobalLock(h) : NULL;
        if (w) { r = (int)yr_from_wide(w, out, cap); GlobalUnlock(h); }
    }
    CloseClipboard();
    return r;
}

int64_t yr_clip_set_text(const char *text, size_t len) {
    int n = MultiByteToWideChar(CP_UTF8, 0, text, (int)len, NULL, 0);
    HGLOBAL g = n > 0 ? GlobalAlloc(GMEM_MOVEABLE, ((size_t)n + 1) * sizeof(wchar_t)) : NULL;
    if (g) {
        wchar_t *w = (wchar_t *)GlobalLock(g);
        MultiByteToWideChar(CP_UTF8, 0, text, (int)len, w, n);
        w[n] = 0;
        GlobalUnlock(g);
        if (OpenClipboard(NULL)) {
            EmptyClipboard();
            if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
            CloseClipboard();
        } else GlobalFree(g);
    }
    return yr_clip_count();
}
