/* Windows: UTF-8 <-> UTF-16 for the wide APIs (os/ only). */
#ifndef YR_WIN_UTIL_H
#define YR_WIN_UTIL_H
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stddef.h>

/* into out (cap bytes, NUL ended), cut at a character: its length */
size_t yr_from_wide(const wchar_t *w, char *out, size_t cap);
#endif
