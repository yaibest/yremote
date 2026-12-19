/* This computer's small lists in the data folder (plans/08 Y5): the devices it lets in without asking (trusted.json:
 * the peer's id as libnpf names it, its name, the permissions given, when) and the access passwords remembered for
 * other computers (saved.json, 0600: the target, the password, when). Each at most `cap` entries, the newest first;
 * parsing trusts nothing (fuzz_lists). Pure. */
#ifndef YR_PROTO_LISTS_H
#define YR_PROTO_LISTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define YR_LIST_FILE_MAX (64u << 10)   /* a list's file read up to this much; a longer one is not read (an empty list) */

typedef struct { char peer[96]; char name[128]; unsigned perms; int64_t at; } yr_trust;
typedef struct { char target[128]; char pw[128]; int64_t at; } yr_saved;

/* parse: false when not a list (n 0); entries without a peer / target, or a duplicate, dropped; at most cap */
bool yr_trust_parse(const char *json, size_t len, yr_trust *out, int cap, int *n);
size_t yr_trust_json(const yr_trust *l, int n, char *out, size_t cap);
bool yr_saved_parse(const char *json, size_t len, yr_saved *out, int cap, int *n);
size_t yr_saved_json(const yr_saved *l, int n, char *out, size_t cap);

#endif
