/* YRemote's own part of the bridge (yremote-kit's android/engine is the rest, in this one library): the device's computers,
 * the platform and the account (libyremote viewer/book.h) for best.yai.yremote.BookEngine. Nothing is decided here. Text
 * crosses as byte arrays of UTF-8, what has many fields as JSON, as in the kit's jni.c. */
#include <stdlib.h>
#include <string.h>
#include <yyjson.h>

#include "yremote_jni.h"
#include "yremote/proto/invite.h"
#include "yremote/viewer/book.h"

#define F(ret, name) JNIEXPORT ret JNICALL Java_best_yai_yremote_BookEngine_##name

static yr_book *book;              /* the one of the process; the interface's thread's, as every call but its news */

/* a byte array as a C string, NUL ended ("" for none); free it */
static char *str(JNIEnv *e, jbyteArray a) {
    jsize n = a ? (*e)->GetArrayLength(e, a) : 0;
    char *s = malloc((size_t)n + 1);
    if (!s) abort();
    if (n) (*e)->GetByteArrayRegion(e, a, 0, n, (jbyte *)s);
    s[n] = 0;
    return s;
}
static jbyteArray bytes(JNIEnv *e, const void *p, size_t n) {
    jbyteArray a = (*e)->NewByteArray(e, (jsize)n);
    if (a && n) (*e)->SetByteArrayRegion(e, a, 0, (jsize)n, p);
    return a;
}
static jbyteArray json(JNIEnv *e, yyjson_mut_doc *d) {
    size_t n = 0;
    char *s = yyjson_mut_write(d, YYJSON_WRITE_ALLOW_INVALID_UNICODE, &n);
    yyjson_mut_doc_free(d);
    if (!s) return NULL;
    jbyteArray a = bytes(e, s, n);
    free(s);
    return a;
}
static yyjson_mut_doc *obj(yyjson_mut_val **root) {
    yyjson_mut_doc *d = yyjson_mut_doc_new(NULL);
    if (!d) abort();
    *root = yyjson_mut_obj(d);
    yyjson_mut_doc_set_root(d, *root);
    return d;
}
#define S(k, v) yyjson_mut_obj_add_strcpy(d, o, k, v)
#define I(k, v) yyjson_mut_obj_add_sint(d, o, k, (int64_t)(v))
#define B(k, v) yyjson_mut_obj_add_bool(d, o, k, v)

static void on_book(void *u) { (void)u; yremote_jni_news(0); }

F(void, open)(JNIEnv *e, jclass k, jbyteArray dir, jbyteArray name) {
    if (book) return;
    char *d = str(e, dir), *n = str(e, name);
    yr_book_cfg c = { .data_dir = d, .name = n, .news = on_book };
    book = yr_book_open(&c);
    free(d);
    free(n);
}
F(jbyteArray, list)(JNIEnv *e, jclass k) {
    static yr_home_entry l[YR_BOOK_ENTRIES];
    bool more = false;
    int n = yr_book_list(book, l, YR_BOOK_ENTRIES, &more);
    yyjson_mut_val *root;
    yyjson_mut_doc *d = obj(&root);
    yyjson_mut_obj_add_bool(d, root, "more", more);
    yyjson_mut_val *a = yyjson_mut_obj_add_arr(d, root, "list");
    for (int i = 0; i < n; i++) {
        yyjson_mut_val *o = yyjson_mut_arr_add_obj(d, a);
        S("target", l[i].target); S("name", l[i].name); S("sub", l[i].sub); I("os", l[i].os);
        I("group", l[i].group); I("online", l[i].online); B("saved", l[i].pinned); B("paired", l[i].recent >= 0); I("last", l[i].last);
        B("number", yr_target_number(l[i].target));
    }
    return json(e, d);
}
F(jbyteArray, platform)(JNIEnv *e, jclass k) {
    yr_book_platform p;
    yr_book_platform_look(book, &p);
    yyjson_mut_val *o;
    yyjson_mut_doc *d = obj(&o);
    S("id", p.id); S("name", p.name); S("address", p.address); B("busy", p.busy); I("why", p.why); S("text", p.text);
    return json(e, d);
}
F(void, platformUse)(JNIEnv *e, jclass k, jbyteArray address, jbyteArray id) {
    char *a = str(e, address), *i = str(e, id);
    yr_book_platform_use(book, a, i);
    free(a);
    free(i);
}
F(void, platformClear)(JNIEnv *e, jclass k) { yr_book_platform_clear(book); }
F(jbyteArray, account)(JNIEnv *e, jclass k) {
    yr_account_state s;
    yr_account_look(yr_book_account(book), &s);
    yyjson_mut_val *o;
    yyjson_mut_doc *d = obj(&o);
    I("account", s.account); S("login", s.login); B("busy", s.busy); B("linking", s.linking); S("url", s.url); S("code", s.code);
    I("why", s.why); S("text", s.text);
    return json(e, d);
}
F(void, login)(JNIEnv *e, jclass k, jbyteArray login, jbyteArray password) {
    char *l = str(e, login), *p = str(e, password);
    yr_account_login(yr_book_account(book), l, p);
    memset(p, 0, strlen(p));
    free(l);
    free(p);
}
/* 0 log in by the browser, 1 not any more, 2 log out, 3 the computers again */
F(void, accountDo)(JNIEnv *e, jclass k, jint what) {
    yr_account *a = yr_book_account(book);
    if (what == 0) yr_account_link(a);
    else if (what == 1) yr_account_link_stop(a);
    else if (what == 2) yr_account_logout(a);
    else yr_account_list(a);
}
F(jboolean, save)(JNIEnv *e, jclass k, jbyteArray target, jbyteArray name, jboolean on) {
    char *t = str(e, target), *n = str(e, name);
    bool ok = yr_book_save(book, t, n, on);
    free(t);
    free(n);
    return ok;
}
F(void, rename)(JNIEnv *e, jclass k, jbyteArray target, jbyteArray note) {
    char *t = str(e, target), *n = str(e, note);
    yr_book_rename(book, t, n);
    free(t);
    free(n);
}
F(void, forget)(JNIEnv *e, jclass k, jbyteArray target) { char *t = str(e, target); yr_book_forget(book, t); free(t); }
F(void, clear)(JNIEnv *e, jclass k) { yr_book_clear(book); }
F(void, reached)(JNIEnv *e, jclass k, jbyteArray target, jbyteArray name, jint os, jint path) {
    char *t = str(e, target), *n = str(e, name);
    yr_book_reached(book, t, n, os, path);
    free(t);
    free(n);
}
/* what was typed as a target: its kind (YR_TARGET_*) in the first byte, the target after it */
F(jbyteArray, target)(JNIEnv *e, jclass k, jbyteArray typed) {
    char *t = str(e, typed), out[130];
    out[1] = 0;
    out[0] = (char)yr_book_target(t, out + 1, sizeof out - 1);
    free(t);
    return bytes(e, out, 1 + strlen(out + 1));
}
F(jbyteArray, numberText)(JNIEnv *e, jclass k, jlong n) { char b[32]; yr_number_text((uint64_t)n, b, sizeof b); return bytes(e, b, strlen(b)); }
F(jbyteArray, invite)(JNIEnv *e, jclass k, jbyteArray text) {
    char *t = str(e, text);
    yr_invite v;
    bool ok = yr_invite_parse(t, strlen(t), &v);
    free(t);
    if (!ok) return NULL;
    yyjson_mut_val *o;
    yyjson_mut_doc *d = obj(&o);
    I("number", v.number); S("code", v.code); S("platform", v.platform); S("address", v.address);
    return json(e, d);
}

/* ---- a session by the book ---- */

typedef struct { const char *target, *secret; } dest;
static yr_phone *open_target(yr_phone_cfg *c, void *u, char *err, size_t cap) { dest *t = u; return yr_book_connect(book, t->target, t->secret, c, err, cap); }

/* the kit's handle (Engine's functions take it); why it did not begin into why[0] (0 is returned) */
F(jlong, connect)(JNIEnv *e, jclass k, jlong key, jbyteArray target, jbyteArray secret, jbyteArray password, jbyteArray name, jint touch,
                  jboolean sound, jboolean tools_only, jobjectArray why) {
    char *t = str(e, target), *s = str(e, secret), *pw = str(e, password), *n = str(e, name);
    yr_phone_cfg c = { .name = n, .access_password = pw, .touch = touch, .sound = sound, .tools_only = tools_only };
    dest d = { t, s };
    jlong h = yremote_jni_open(e, &c, key, open_target, &d, why);
    memset(s, 0, strlen(s));
    memset(pw, 0, strlen(pw));
    free(t); free(s); free(pw); free(n);
    return h;
}
