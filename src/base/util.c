#include "base/util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void oom(void) {
    fputs("yremote: out of memory\n", stderr);
    abort();
}

void *yr_malloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) oom();
    return p;
}

void *yr_calloc(size_t n, size_t size) {
    void *p = calloc(n ? n : 1, size ? size : 1);
    if (!p) oom();
    return p;
}

void *yr_realloc(void *p, size_t n) {
    void *q = realloc(p, n ? n : 1);
    if (!q) oom();
    return q;
}

char *yr_strdup(const char *s) { return s ? yr_strndup(s, strlen(s)) : NULL; }

char *yr_strndup(const char *s, size_t n) {
    char *d = yr_malloc(n + 1);
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

size_t yr_utf8_cut(const char *s, size_t len, size_t max) {
    if (len <= max) return len;
    while (max && ((unsigned char)s[max] & 0xC0) == 0x80) max--;   /* s[max] starts the next character */
    return max;
}

size_t yr_utf8_ceil(const char *s, size_t len, size_t at) {
    while (at < len && ((unsigned char)s[at] & 0xC0) == 0x80) at++;
    return at;
}

size_t yr_utf8_trim(const char *s, size_t len) {
    size_t i = len;
    int k = 0;
    while (i && k < 3 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) { i--; k++; }
    if (!i) return len;
    unsigned char lead = (unsigned char)s[i - 1];
    int need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    return lead >= 0xC0 && need > k + 1 ? i - 1 : len;   /* (other bad bytes are left as they are) */
}

bool yr_utf8_valid(const char *s, size_t len) {
    const unsigned char *p = (const unsigned char *)s;
    size_t i = 0;
    while (i < len) {
        unsigned c = p[i];
        if (!c) return false;
        int n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        if (n < 0 || (n == 1 && c < 0xC2) || (n == 3 && c > 0xF4)) return false;
        if ((size_t)n > len - i - 1) return false;   /* (the continuation bytes are not all there) */
        unsigned cp = n ? c & (0x3F >> n) : c;
        for (int k = 1; k <= n; k++) {
            if ((p[i + (size_t)k] & 0xC0) != 0x80) return false;
            cp = cp << 6 | (p[i + (size_t)k] & 0x3F);
        }
        if ((n == 2 && cp < 0x800) || (n == 3 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp <= 0xDFFF))
            return false;
        i += (size_t)n + 1;
    }
    return true;
}

int yr_snprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
    if (!cap || r < 0) return r;
    size_t len = (size_t)r < cap ? (size_t)r : cap - 1, t = yr_utf8_trim(buf, len);
    if (t == len) return r;
    buf[t] = 0;
    return (size_t)r < cap ? (int)t : r;
}

void yr_buf_init(yr_buf *b, size_t max) {
    memset(b, 0, sizeof *b);
    b->max = max;
}

bool yr_buf_append(yr_buf *b, const void *s, size_t n) {
    if (n > b->max - b->len) return false;
    if (b->len + n > b->cap) {
        size_t c = b->cap ? b->cap : 256;
        while (c < b->len + n) c *= 2;
        if (c > b->max) c = b->max;
        b->p = yr_realloc(b->p, c);
        b->cap = c;
    }
    if (n) memcpy(b->p + b->len, s, n);
    b->len += n;
    return true;
}

void yr_buf_drop(yr_buf *b, size_t n) {
    if (n >= b->len) { b->len = 0; return; }
    memmove(b->p, b->p + n, b->len - n);
    b->len -= n;
}

void yr_buf_free(yr_buf *b) {
    free(b->p);
    b->p = NULL;
    b->len = b->cap = 0;
}
