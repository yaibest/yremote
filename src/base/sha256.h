/* SHA-256 and HMAC-SHA256 (FIPS 180-4, RFC 2104), for signing requests (a provider's quota API that wants its own
 * signature: Volcengine's). Not for passwords, not constant time. Pure. */
#ifndef YR_SHA256_H
#define YR_SHA256_H

#include <stddef.h>
#include <stdint.h>

typedef struct { uint32_t h[8]; uint64_t len; unsigned char buf[64]; size_t nbuf; } yr_sha256;

void yr_sha256_init(yr_sha256 *s);
void yr_sha256_add(yr_sha256 *s, const void *data, size_t n);
void yr_sha256_done(yr_sha256 *s, unsigned char out[32]);
void yr_sha256_of(const void *data, size_t n, unsigned char out[32]);
void yr_hmac_sha256(const void *key, size_t keylen, const void *data, size_t n, unsigned char out[32]);
void yr_hex(const unsigned char *b, size_t n, char *out);   /* 2n lower-case digits and a NUL */

#endif
