#include "proto/lists.h"
#include "base/util.h"

#include <stdlib.h>
#include <string.h>
#include <yyjson.h>

static void field(yyjson_val *o, const char *key, char *out, size_t cap) {
    yyjson_val *v = yyjson_obj_get(o, key);
    out[0] = 0;
    if (!yyjson_is_str(v)) return;
    const char *s = yyjson_get_str(v);
    size_t n = yyjson_get_len(v);
    if (!yr_utf8_valid(s, n) || memchr(s, 0, n)) return;
    n = yr_utf8_cut(s, n, cap - 1);
    memcpy(out, s, n);
    out[n] = 0;
}

static int64_t num(yyjson_val *o, const char *key) {
    yyjson_val *v = yyjson_obj_get(o, key);
    if (!yyjson_is_int(v) || (yyjson_is_uint(v) && yyjson_get_uint(v) > (uint64_t)INT64_MAX)) return 0;
    int64_t x = yyjson_get_sint(v);
    return x < 0 ? 0 : x;
}

static yyjson_doc *read_arr(const char *json, size_t len, yyjson_val **arr) {
    if (!json || len > YR_LIST_FILE_MAX) return NULL;
    yyjson_doc *d = yyjson_read(json, len, 0);
    if (!d) return NULL;
    *arr = yyjson_doc_get_root(d);
    if (!yyjson_is_arr(*arr)) { yyjson_doc_free(d); return NULL; }
    return d;
}

static size_t finish(yyjson_mut_doc *d, yyjson_mut_val *a, char *out, size_t cap) {
    yyjson_mut_doc_set_root(d, a);
    size_t n = 0;
    char *s = yyjson_mut_write(d, YYJSON_WRITE_PRETTY, &n);
    yyjson_mut_doc_free(d);
    if (!s) return 0;
    size_t r = 0;
    if (n < cap) { memcpy(out, s, n); out[n] = 0; r = n; }
    free(s);
    return r;
}

bool yr_trust_parse(const char *json, size_t len, yr_trust *out, int cap, int *n) {
    *n = 0;
    yyjson_val *a, *o;
    yyjson_doc *d = read_arr(json, len, &a);
    if (!d) return false;
    size_t i, m;
    yyjson_arr_foreach(a, i, m, o) {
        if (*n >= cap) break;
        if (!yyjson_is_obj(o)) continue;
        yr_trust *e = &out[*n];
        memset(e, 0, sizeof *e);
        field(o, "peer", e->peer, sizeof e->peer);
        if (!e->peer[0]) continue;
        bool dup = false;
        for (int k = 0; k < *n && !dup; k++) dup = !strcmp(out[k].peer, e->peer);
        if (dup) continue;
        field(o, "name", e->name, sizeof e->name);
        e->perms = (unsigned)(num(o, "perms") & 0xffff);
        e->at = num(o, "at");
        (*n)++;
    }
    yyjson_doc_free(d);
    return true;
}

size_t yr_trust_json(const yr_trust *l, int n, char *out, size_t cap) {
    yyjson_mut_doc *d = yyjson_mut_doc_new(NULL);
    yyjson_mut_val *a = yyjson_mut_arr(d);
    for (int i = 0; i < n; i++) {
        yyjson_mut_val *o = yyjson_mut_obj(d);
        yyjson_mut_obj_add_str(d, o, "peer", l[i].peer);
        yyjson_mut_obj_add_str(d, o, "name", l[i].name);
        yyjson_mut_obj_add_int(d, o, "perms", (int64_t)l[i].perms);
        yyjson_mut_obj_add_int(d, o, "at", l[i].at);
        yyjson_mut_arr_append(a, o);
    }
    return finish(d, a, out, cap);
}

bool yr_saved_parse(const char *json, size_t len, yr_saved *out, int cap, int *n) {
    *n = 0;
    yyjson_val *a, *o;
    yyjson_doc *d = read_arr(json, len, &a);
    if (!d) return false;
    size_t i, m;
    yyjson_arr_foreach(a, i, m, o) {
        if (*n >= cap) break;
        if (!yyjson_is_obj(o)) continue;
        yr_saved *e = &out[*n];
        memset(e, 0, sizeof *e);
        field(o, "target", e->target, sizeof e->target);
        field(o, "pw", e->pw, sizeof e->pw);
        if (!e->target[0] || !e->pw[0]) continue;
        bool dup = false;
        for (int k = 0; k < *n && !dup; k++) dup = !strcmp(out[k].target, e->target);
        if (dup) continue;
        e->at = num(o, "at");
        (*n)++;
    }
    yyjson_doc_free(d);
    return true;
}

size_t yr_saved_json(const yr_saved *l, int n, char *out, size_t cap) {
    yyjson_mut_doc *d = yyjson_mut_doc_new(NULL);
    yyjson_mut_val *a = yyjson_mut_arr(d);
    for (int i = 0; i < n; i++) {
        yyjson_mut_val *o = yyjson_mut_obj(d);
        yyjson_mut_obj_add_str(d, o, "target", l[i].target);
        yyjson_mut_obj_add_str(d, o, "pw", l[i].pw);
        yyjson_mut_obj_add_int(d, o, "at", l[i].at);
        yyjson_mut_arr_append(a, o);
    }
    return finish(d, a, out, cap);
}
