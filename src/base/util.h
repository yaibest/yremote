/* Small shared helpers: owned strings, UTF-8 safe cutting and formatting, a growable byte buffer.
 * Adapted from ycode's src/base/util.c (our own code, Apache-2.0). */
#ifndef YR_UTIL_H
#define YR_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__GNUC__) || defined(__clang__)
#define YR_PRINTF_FMT(f, a) __attribute__((format(printf, f, a)))
#else
#define YR_PRINTF_FMT(f, a)
#endif

#define YR_COUNT(a) (sizeof(a) / sizeof((a)[0]))

/* small allocations that fail are fatal (CLAUDE.md): these abort instead of returning NULL */
void *yr_malloc(size_t n);
void *yr_calloc(size_t n, size_t size);
void *yr_realloc(void *p, size_t n);
char *yr_strdup(const char *s);                 /* NULL stays NULL */
char *yr_strndup(const char *s, size_t n);

/* UTF-8 safe cutting: every cut of text by a byte count goes through these, so a character is never split */
size_t yr_utf8_cut(const char *s, size_t len, size_t max);   /* at most max of s's len bytes, ending at a character */
size_t yr_utf8_ceil(const char *s, size_t len, size_t at);   /* at, or past it to where the next character starts */
size_t yr_utf8_trim(const char *s, size_t len);              /* len without an unfinished character at the end */
bool yr_utf8_valid(const char *s, size_t len);               /* well formed UTF-8, no NUL */
/* snprintf, and an unfinished character at the end of what was written taken off. Bare snprintf is not used in src/
 * (tools/check-deps.sh). Returns snprintf's count, or the shorter length when one was taken off and the output fitted */
int yr_snprintf(char *buf, size_t cap, const char *fmt, ...) YR_PRINTF_FMT(3, 4);

/* a growable byte buffer with a cap: past cap an append fails (false) and nothing is added */
typedef struct {
    uint8_t *p;
    size_t len, cap, max;
} yr_buf;
void yr_buf_init(yr_buf *b, size_t max);
bool yr_buf_append(yr_buf *b, const void *s, size_t n);
void yr_buf_drop(yr_buf *b, size_t n);   /* the first n bytes gone */
void yr_buf_free(yr_buf *b);

#endif
