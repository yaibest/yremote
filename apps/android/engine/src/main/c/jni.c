/* The bridge between Kotlin and the engine (apps/engine, libyremote's viewer): one object, best.yai.yremote.engine.Engine,
 * whose external functions land here. Nothing is decided here.
 *
 * Text crosses as byte arrays of UTF-8 (JNI's own strings are "modified UTF-8": an emoji in a file's name would not
 * survive them), what has many fields as JSON. Back into Kotlin: news, sign, clip (a session or the book by its key) and
 * http, from any thread; the engine's threads are attached once and detached when they end. */
#include <android/native_window_jni.h>
#include <jni.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <yyjson.h>

#include "painter.h"
#include "phone_main.h"
#include "yremote/os/android.h"
#include "yremote/proto/invite.h"
#include "yremote/session/tasks.h"
#include "yremote/viewer/book.h"

#define F(ret, name) JNIEXPORT ret JNICALL Java_best_yai_yremote_engine_Engine_##name
#define PH(h) ((session *)(intptr_t)(h))

static JavaVM *vm;
static jclass cls;                 /* a global reference to Engine */
static jmethodID m_news, m_sign, m_clip, m_http;
static pthread_key_t attached;
static yr_book *book;              /* the one of the process; the interface's thread's, as every call but the hooks */

typedef struct {
    yr_phone *p;
    jlong key;
    yr_phone_looks seen;           /* what was said last */
    bool said;
} session;

/* ---- helpers ---- */

static void detach(void *env) { (void)env; (*vm)->DetachCurrentThread(vm); }

static JNIEnv *env_here(void) {
    JNIEnv *e = NULL;
    if ((*vm)->GetEnv(vm, (void **)&e, JNI_VERSION_1_6) == JNI_OK) return e;
    JavaVMAttachArgs a = { JNI_VERSION_1_6, "yremote", NULL };
    if ((*vm)->AttachCurrentThread(vm, &e, &a) != JNI_OK) return NULL;
    pthread_setspecific(attached, e);
    return e;
}
static bool threw(JNIEnv *e) {
    if (!(*e)->ExceptionCheck(e)) return false;
    (*e)->ExceptionDescribe(e);
    (*e)->ExceptionClear(e);
    return true;
}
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
    char *s = yyjson_mut_write(d, YYJSON_WRITE_ALLOW_INVALID_UNICODE, &n);   /* (a name that is not text: replaced where it is read) */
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

/* ---- the engine's hooks ---- */

static void ring_bell(jlong key) {
    JNIEnv *e = env_here();
    if (!e) return;
    (*e)->CallStaticVoidMethod(e, cls, m_news, key);
    threw(e);
}
static void on_book(void *u) { (void)u; ring_bell(0); }
static void on_news(void *u) { ring_bell(((session *)u)->key); }
static void on_sign(void *u, int what) {
    JNIEnv *e = env_here();
    if (!e) return;
    (*e)->CallStaticVoidMethod(e, cls, m_sign, ((session *)u)->key, (jint)what);
    threw(e);
}
static void on_clip(void *u, const char *text, size_t len) {
    JNIEnv *e = env_here();
    if (!e || (*e)->PushLocalFrame(e, 4)) return;
    jbyteArray t = bytes(e, text, len);
    if (t) (*e)->CallStaticVoidMethod(e, cls, m_clip, ((session *)u)->key, t);
    threw(e);
    (*e)->PopLocalFrame(e, NULL);
}
/* Engine.http gives the status as four bytes (big endian) and the body, or -1 and why */
static int on_http(const char *url, const char *body, size_t body_len, int timeout_s, char **out, size_t *out_len, char *err, size_t errcap) {
    JNIEnv *e = env_here();
    int status = -1;
    if (errcap) err[0] = 0;
    if (!e || (*e)->PushLocalFrame(e, 8)) return -1;
    jbyteArray u = bytes(e, url, strlen(url)), b = body ? bytes(e, body, body_len) : NULL;
    jbyteArray r = u ? (*e)->CallStaticObjectMethod(e, cls, m_http, u, b, (jint)timeout_s) : NULL;
    if (!threw(e) && r) {
        jsize n = (*e)->GetArrayLength(e, r);
        char *s = str(e, r);
        if (n >= 4) {
            status = (int)((uint32_t)(uint8_t)s[0] << 24 | (uint32_t)(uint8_t)s[1] << 16 | (uint32_t)(uint8_t)s[2] << 8 | (uint8_t)s[3]);
            size_t k = (size_t)n - 4;
            if (status < 0) { if (errcap) { if (k >= errcap) k = errcap - 1; memcpy(err, s + 4, k); err[k] = 0; } }
            else { memmove(s, s + 4, k + 1); *out = s; *out_len = k; s = NULL; }
        }
        free(s);
    }
    (*e)->PopLocalFrame(e, NULL);
    return status;
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *v, void *reserved) {
    vm = v;
    JNIEnv *e = NULL;
    if ((*v)->GetEnv(v, (void **)&e, JNI_VERSION_1_6) != JNI_OK) return -1;
    pthread_key_create(&attached, detach);
    jclass c = (*e)->FindClass(e, "best/yai/yremote/engine/Engine");
    if (!c) return -1;
    cls = (*e)->NewGlobalRef(e, c);
    m_news = (*e)->GetStaticMethodID(e, cls, "news", "(J)V");
    m_sign = (*e)->GetStaticMethodID(e, cls, "sign", "(JI)V");
    m_clip = (*e)->GetStaticMethodID(e, cls, "clip", "(J[B)V");
    m_http = (*e)->GetStaticMethodID(e, cls, "http", "([B[BI)[B");
    if (!m_news || !m_sign || !m_clip || !m_http) return -1;
    yremote_phone_start();
    yr_android_http(on_http);
    return JNI_VERSION_1_6;
}

F(void, decoder)(JNIEnv *e, jclass k, jint codec, jbyteArray name, jint w, jint h, jint fps, jboolean hw) {
    char *n = str(e, name);
    yr_android_decoder((uint8_t)codec, n, w, h, fps, hw);
    free(n);
}

/* ---- the book ---- */

F(void, bookOpen)(JNIEnv *e, jclass k, jbyteArray dir, jbyteArray name) {
    if (book) return;
    char *d = str(e, dir), *n = str(e, name);
    yr_book_cfg c = { .data_dir = d, .name = n, .news = on_book };
    book = yr_book_open(&c);
    free(d);
    free(n);
}
F(jbyteArray, bookList)(JNIEnv *e, jclass k) {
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
F(jbyteArray, bookPlatform)(JNIEnv *e, jclass k) {
    yr_book_platform p;
    yr_book_platform_look(book, &p);
    yyjson_mut_val *o;
    yyjson_mut_doc *d = obj(&o);
    S("id", p.id); S("name", p.name); S("address", p.address); B("busy", p.busy); I("why", p.why); S("text", p.text);
    return json(e, d);
}
F(void, bookPlatformUse)(JNIEnv *e, jclass k, jbyteArray address, jbyteArray id) {
    char *a = str(e, address), *i = str(e, id);
    yr_book_platform_use(book, a, i);
    free(a);
    free(i);
}
F(void, bookPlatformClear)(JNIEnv *e, jclass k) { yr_book_platform_clear(book); }
F(jbyteArray, bookAccount)(JNIEnv *e, jclass k) {
    yr_account_state s;
    yr_account_look(yr_book_account(book), &s);
    yyjson_mut_val *o;
    yyjson_mut_doc *d = obj(&o);
    I("account", s.account); S("login", s.login); B("busy", s.busy); B("linking", s.linking); S("url", s.url); S("code", s.code);
    I("why", s.why); S("text", s.text);
    return json(e, d);
}
F(void, bookLogin)(JNIEnv *e, jclass k, jbyteArray login, jbyteArray password) {
    char *l = str(e, login), *p = str(e, password);
    yr_account_login(yr_book_account(book), l, p);
    memset(p, 0, strlen(p));
    free(l);
    free(p);
}
/* 0 log in by the browser, 1 not any more, 2 log out, 3 the computers again */
F(void, bookAccountDo)(JNIEnv *e, jclass k, jint what) {
    yr_account *a = yr_book_account(book);
    if (what == 0) yr_account_link(a);
    else if (what == 1) yr_account_link_stop(a);
    else if (what == 2) yr_account_logout(a);
    else yr_account_list(a);
}
F(jboolean, bookSave)(JNIEnv *e, jclass k, jbyteArray target, jbyteArray name, jboolean on) {
    char *t = str(e, target), *n = str(e, name);
    bool ok = yr_book_save(book, t, n, on);
    free(t);
    free(n);
    return ok;
}
F(void, bookRename)(JNIEnv *e, jclass k, jbyteArray target, jbyteArray note) {
    char *t = str(e, target), *n = str(e, note);
    yr_book_rename(book, t, n);
    free(t);
    free(n);
}
F(void, bookForget)(JNIEnv *e, jclass k, jbyteArray target) { char *t = str(e, target); yr_book_forget(book, t); free(t); }
F(void, bookClear)(JNIEnv *e, jclass k) { yr_book_clear(book); }
F(void, bookReached)(JNIEnv *e, jclass k, jbyteArray target, jbyteArray name, jint os, jint path) {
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

/* ---- a session ---- */

/* why it did not begin into why[0] (0 is returned) */
F(jlong, open)(JNIEnv *e, jclass k, jlong key, jbyteArray target, jbyteArray secret, jbyteArray password, jbyteArray name, jint touch,
               jboolean sound, jboolean tools_only, jobjectArray why) {
    char *t = str(e, target), *s = str(e, secret), *pw = str(e, password), *n = str(e, name), err[256] = "";
    session *x = calloc(1, sizeof *x);
    if (!x) abort();
    x->key = key;
    yr_phone_cfg c = { .name = n, .access_password = pw, .touch = touch, .sound = sound, .tools_only = tools_only,
                       .news = on_news, .sign = on_sign, .clip = on_clip, .u = x };
    x->p = yr_book_connect(book, t, s, &c, err, sizeof err);
    memset(s, 0, strlen(s));
    memset(pw, 0, strlen(pw));
    free(t); free(s); free(pw); free(n);
    if (x->p) return (jlong)(intptr_t)x;
    free(x);
    jbyteArray b = bytes(e, err, strlen(err));
    if (b) (*e)->SetObjectArrayElement(e, why, 0, b);
    return 0;
}
F(void, close)(JNIEnv *e, jclass k, jlong h) { yr_phone_close(PH(h)->p); free(PH(h)); }

/* NULL: as it was at the last look */
F(jbyteArray, look)(JNIEnv *e, jclass k, jlong h) {
    session *x = PH(h);
    yr_phone_looks l;
    yr_phone_look(x->p, &l);
    if (x->said && !l.tasks && !memcmp(&l, &x->seen, sizeof l)) return NULL;
    x->seen = l;
    x->seen.tasks = false;
    x->said = true;
    yyjson_mut_val *o;
    yyjson_mut_doc *d = obj(&o);
    I("state", l.state); S("why", l.why); S("host", l.host_name); I("grant", l.grant); I("os", l.host_os); I("cursor", l.cursor);
    I("displays", l.ndisplays); I("display", l.display); I("mods", l.mods); I("locked", l.locked); B("files", l.files); B("terms", l.terms); B("tasks", l.tasks); B("sas", l.sas); B("modes", l.modes);
    return json(e, d);
}

static jbyteArray fs_json(JNIEnv *e, const yr_fs_reply *r) {
    yyjson_mut_val *o;
    yyjson_mut_doc *d = obj(&o);
    I("req", r->req); I("status", r->status); B("more", r->more); I("left", r->left_out);
    yyjson_mut_val *a = yyjson_mut_obj_add_arr(d, o, "items");
    size_t at = 0;
    yr_fs_entry f;
    yr_fs_place p;
    if (r->status == YR_FS_OK && r->op == YR_FS_LIST) {
        while (yr_fs_entry_next(r, &at, &f)) {
            yyjson_mut_val *i = yyjson_mut_arr_add_arr(d, a);
            yyjson_mut_arr_add_strncpy(d, i, f.name, f.name_len);
            yyjson_mut_arr_add_int(d, i, f.kind);
            yyjson_mut_arr_add_int(d, i, f.flags);
            yyjson_mut_arr_add_sint(d, i, (int64_t)f.size);
            yyjson_mut_arr_add_sint(d, i, f.mtime);
        }
    } else if (r->status == YR_FS_OK && r->op == YR_FS_PLACES) {
        while (yr_fs_place_next(r, &at, &p)) {
            yyjson_mut_val *i = yyjson_mut_arr_add_arr(d, a);
            yyjson_mut_arr_add_strncpy(d, i, p.path, p.path_len);
            yyjson_mut_arr_add_strncpy(d, i, p.name, p.name_len);
            yyjson_mut_arr_add_int(d, i, p.kind);
            yyjson_mut_arr_add_sint(d, i, (int64_t)p.size);
            yyjson_mut_arr_add_sint(d, i, (int64_t)p.room);
        }
    }
    return json(e, d);
}
/* everything that waits, one call of sink (Engine.Sink) each */
F(void, events)(JNIEnv *e, jclass k, jlong h, jobject sink) {
    yr_phone *p = PH(h)->p;
    yr_phone_ev *v = yr_phone_next(p);
    if (!v) return;
    jclass sc = (*e)->GetObjectClass(e, sink);
    jmethodID fs = (*e)->GetMethodID(e, sc, "files", "([B)V"), term = (*e)->GetMethodID(e, sc, "terminal", "(IIIIZZ[B)V");
    for (; v; v = yr_phone_next(p)) {
        if ((*e)->PushLocalFrame(e, 4)) { yr_phone_ev_free(v); return; }
        if (v->is_fs) {
            jbyteArray j = fs_json(e, &v->fs);
            if (j) (*e)->CallVoidMethod(e, sink, fs, j);
        } else {
            const yr_term_ev *t = &v->term;
            jbyteArray b = t->data ? bytes(e, t->data, t->len) : NULL;
            (*e)->CallVoidMethod(e, sink, term, (jint)t->kind, (jint)t->term, (jint)t->why, (jint)t->status, (jboolean)t->lost,
                                 (jboolean)(t->shells && t->shells->locked), b);
        }
        yr_phone_ev_free(v);
        threw(e);
        (*e)->PopLocalFrame(e, NULL);
    }
}

/* decoded, failed, bytes, rtt ms, decode ms, path, state */
F(void, stats)(JNIEnv *e, jclass k, jlong h, jdoubleArray out) {
    yr_viewer_stats s;
    yr_phone_stats(PH(h)->p, &s);
    jdouble v[] = { (double)s.decoded, (double)s.decode_failed, (double)s.bytes_in, s.rtt_ms, s.decode_p50, s.path, s.state };
    (*e)->SetDoubleArrayRegion(e, out, 0, 7, v);
}

/* ---- the picture, the fingers, the keys ---- */

F(jlong, painterNew)(JNIEnv *e, jclass k) { return (jlong)(intptr_t)painter_new(); }
F(void, painterFree)(JNIEnv *e, jclass k, jlong p) { painter_free((painter *)(intptr_t)p); }
F(void, painterSurface)(JNIEnv *e, jclass k, jlong p, jobject surface) {
    painter_surface((painter *)(intptr_t)p, surface ? ANativeWindow_fromSurface(e, surface) : NULL);
}
F(void, painterFigures)(JNIEnv *e, jclass k, jlong p, jdoubleArray out) {
    jdouble v[2];
    painter_figures((painter *)(intptr_t)p, &v[0], &v[1]);
    (*e)->SetDoubleArrayRegion(e, out, 0, 2, v);
}
/* the newest picture, when there is one, and where it is now, to the painter. at: x, y, w, h, the pointer's x and y (points),
 * the zoom. A new picture's size as w << 16 | h, 0 the same one */
F(jint, show)(JNIEnv *e, jclass k, jlong h, jlong pa, jfloat density, jfloatArray at) {
    yr_phone *p = PH(h)->p;
    yr_vpic pic;
    yr_pic_meta m;
    jint size = 0;
    bool fresh = yr_phone_picture(p, &pic, &m);
    if (fresh) size = (jint)((uint32_t)pic.w << 16 | pic.h);
    yr_phone_place_t r;
    yr_phone_place(p, &r);
    float px[4] = { r.x * density, r.y * density, r.w * density, r.h * density };
    painter_show((painter *)(intptr_t)pa, fresh ? &pic : NULL, &m, px);
    jfloat v[7] = { r.x, r.y, r.w, r.h, r.px, r.py, r.zoom };
    (*e)->SetFloatArrayRegion(e, at, 0, 7, v);
    return size;
}
F(void, area)(JNIEnv *e, jclass k, jlong h, jfloat w, jfloat ht, jfloat density, jfloat cover) { yr_phone_area(PH(h)->p, w, ht, density, cover); }
F(void, zoom)(JNIEnv *e, jclass k, jlong h, jfloat z) { yr_phone_zoom(PH(h)->p, z); }
F(void, fill)(JNIEnv *e, jclass k, jlong h, jboolean on) { yr_phone_fill(PH(h)->p, on); }
F(void, split)(JNIEnv *e, jclass k, jlong h, jboolean on) { yr_phone_split(PH(h)->p, on); }
F(void, speed)(JNIEnv *e, jclass k, jlong h, jfloat s) { yr_phone_speed(PH(h)->p, s); }
F(void, lookOnly)(JNIEnv *e, jclass k, jlong h, jboolean on) { yr_phone_look_only(PH(h)->p, on); }
F(void, touchMode)(JNIEnv *e, jclass k, jlong h, jint mode) { yr_phone_touch_mode(PH(h)->p, mode); }
F(void, fingers)(JNIEnv *e, jclass k, jlong h, jint what, jintArray ids, jfloatArray xy, jint n, jdouble now) {
    yr_finger f[16];
    jint id[16];
    jfloat at[32];
    if (n > 16) n = 16;
    (*e)->GetIntArrayRegion(e, ids, 0, n, id);
    (*e)->GetFloatArrayRegion(e, xy, 0, n * 2, at);
    for (int i = 0; i < n; i++) f[i] = (yr_finger){ id[i], at[i * 2], at[i * 2 + 1] };
    yr_phone_fingers(PH(h)->p, what, f, n, now);
}
F(jboolean, tick)(JNIEnv *e, jclass k, jlong h, jdouble now) { return yr_phone_tick(PH(h)->p, now); }
F(void, button)(JNIEnv *e, jclass k, jlong h, jint b, jboolean down) { yr_phone_button(PH(h)->p, b, down); }
F(void, mouse)(JNIEnv *e, jclass k, jlong h, jfloat x, jfloat y) { yr_phone_mouse(PH(h)->p, x, y); }
F(void, mouseGone)(JNIEnv *e, jclass k, jlong h) { yr_phone_mouse_gone(PH(h)->p); }
F(void, mouseButton)(JNIEnv *e, jclass k, jlong h, jint b, jboolean down, jfloat x, jfloat y) { yr_phone_mouse_button(PH(h)->p, b, down, x, y); }
F(void, wheel)(JNIEnv *e, jclass k, jlong h, jfloat dx, jfloat dy, jboolean notches) { yr_phone_wheel(PH(h)->p, dx, dy, notches); }
F(void, wheelRun)(JNIEnv *e, jclass k, jlong h, jfloat vx, jfloat vy, jdouble now) { yr_phone_wheel_run(PH(h)->p, vx, vy, now); }
F(void, pinch)(JNIEnv *e, jclass k, jlong h, jfloat factor, jfloat x, jfloat y) { yr_phone_pinch(PH(h)->p, factor, x, y); }
F(jboolean, key)(JNIEnv *e, jclass k, jlong h, jint usage, jboolean down, jboolean composing) { return yr_phone_key(PH(h)->p, (uint16_t)usage, down, composing); }
F(void, keymap)(JNIEnv *e, jclass k, jlong h, jint preset) { yr_phone_keymap(PH(h)->p, preset); }
F(void, typing)(JNIEnv *e, jclass k, jlong h, jboolean on) { yr_phone_typing(PH(h)->p, on); }
F(void, desk)(JNIEnv *e, jclass k, jlong h, jint what) { yr_phone_desk(PH(h)->p, what); }
/* the resolutions of the display shown, width and height each: its own, the one now, the one that fits (0, 0 none), then all; NULL none told */
F(jintArray, modes)(JNIEnv *e, jclass k, jlong h) {
    yr_dmodes d;
    yr_dmode fit;
    if (!yr_phone_modes(PH(h)->p, &d, &fit)) return NULL;
    jint v[2 * (3 + YR_DMODES_MAX)] = { d.own.w, d.own.h, d.now.w, d.now.h, fit.w, fit.h };
    int n = d.n < YR_DMODES_MAX ? d.n : YR_DMODES_MAX;
    for (int i = 0; i < n; i++) { v[6 + 2 * i] = d.m[i].w; v[7 + 2 * i] = d.m[i].h; }
    jintArray a = (*e)->NewIntArray(e, 6 + 2 * n);
    if (a) (*e)->SetIntArrayRegion(e, a, 0, 6 + 2 * n, v);
    return a;
}
F(void, mode)(JNIEnv *e, jclass k, jlong h, jint w, jint ht) { yr_phone_mode(PH(h)->p, (uint16_t)w, (uint16_t)ht); }
F(void, tapKey)(JNIEnv *e, jclass k, jlong h, jint usage) { yr_phone_tap_key(PH(h)->p, (uint16_t)usage); }
F(void, mod)(JNIEnv *e, jclass k, jlong h, jint usage) { yr_phone_mod(PH(h)->p, (uint16_t)usage); }
F(void, padKey)(JNIEnv *e, jclass k, jlong h, jint usage, jboolean down) { yr_phone_pad_key(PH(h)->p, (uint16_t)usage, down); }
F(void, shortcut)(JNIEnv *e, jclass k, jlong h, jint id) { yr_phone_shortcut(PH(h)->p, id); }
/* a row of the drawn keyboard: usage and width each */
F(jintArray, padRow)(JNIEnv *e, jclass k, jint page, jint row) {
    yr_kp_key r[YR_KP_KEYS];
    jint v[2 * YR_KP_KEYS];
    int n = yr_kp_row(page, row, r);
    for (int i = 0; i < n; i++) { v[2 * i] = r[i].usage; v[2 * i + 1] = r[i].width; }
    jintArray a = (*e)->NewIntArray(e, 2 * n);
    if (a) (*e)->SetIntArrayRegion(e, a, 0, 2 * n, v);
    return a;
}
F(jbyteArray, padLabel)(JNIEnv *e, jclass k, jint usage, jboolean shift, jint page, jint os) {
    char l[32];
    yr_kp_label((uint16_t)usage, shift, page, os, l, sizeof l);
    return bytes(e, l, strlen(l));
}
F(jbyteArray, shortcutKeys)(JNIEnv *e, jclass k, jint id, jint os) {
    char l[48];
    yr_sc_label(id, os, l, sizeof l);
    return bytes(e, l, strlen(l));
}
F(void, text)(JNIEnv *e, jclass k, jlong h, jbyteArray text) { char *t = str(e, text); yr_phone_text(PH(h)->p, t); free(t); }
F(void, clipSend)(JNIEnv *e, jclass k, jlong h, jbyteArray text) { char *t = str(e, text); yr_phone_clip(PH(h)->p, t); free(t); }
F(void, display)(JNIEnv *e, jclass k, jlong h, jint i) { yr_phone_display(PH(h)->p, i); }
F(void, away)(JNIEnv *e, jclass k, jlong h) { yr_phone_away(PH(h)->p); }
F(void, back)(JNIEnv *e, jclass k, jlong h, jdouble s) { yr_phone_back(PH(h)->p, s); }
F(void, networkChanged)(JNIEnv *e, jclass k, jlong h) { yr_phone_network_changed(PH(h)->p); }
F(void, pictureOn)(JNIEnv *e, jclass k, jlong h) { yr_phone_picture_on(PH(h)->p); }
F(void, cover)(JNIEnv *e, jclass k, jlong h, jboolean on) { yr_phone_cover(PH(h)->p, on); }
F(void, volume)(JNIEnv *e, jclass k, jlong h, jfloat v) { yr_viewer_volume(yr_phone_viewer(PH(h)->p), v); }
F(void, quality)(JNIEnv *e, jclass k, jlong h, jint q) { yr_viewer_mode(yr_phone_viewer(PH(h)->p), q); }
F(void, sas)(JNIEnv *e, jclass k, jlong h) { yr_viewer_sas(yr_phone_viewer(PH(h)->p)); }

/* ---- files ---- */

F(jint, fs)(JNIEnv *e, jclass k, jlong h, jint op, jbyteArray path, jbyteArray arg) {
    char *p = str(e, path), *a = arg ? str(e, arg) : NULL;
    uint32_t r = yr_viewer_fs(yr_phone_viewer(PH(h)->p), (uint8_t)op, p, a);
    free(p);
    free(a);
    return (jint)r;
}
/* out: paths of this phone's into the folder dir over there; else the other way */
F(jint, move)(JNIEnv *e, jclass k, jlong h, jboolean out, jobjectArray paths, jbyteArray dir) {
    jsize n = (*e)->GetArrayLength(e, paths);
    char **p = calloc((size_t)n + 1, sizeof *p), *d = str(e, dir);
    if (!p) abort();
    for (jsize i = 0; i < n; i++) {
        jbyteArray one = (*e)->GetObjectArrayElement(e, paths, i);
        p[i] = str(e, one);
        (*e)->DeleteLocalRef(e, one);
    }
    yr_viewer *v = yr_phone_viewer(PH(h)->p);
    uint32_t id = out ? yr_viewer_put(v, (const char *const *)p, n, d) : yr_viewer_get(v, (const char *const *)p, n, d);
    for (jsize i = 0; i < n; i++) free(p[i]);
    free(p);
    free(d);
    return (jint)id;
}
F(jbyteArray, tasks)(JNIEnv *e, jclass k, jlong h) {
    static yr_task_info l[YR_TASKS_KEEP];
    int n = yr_tasks_list(yr_viewer_tasks(yr_phone_viewer(PH(h)->p)), l, YR_TASKS_KEEP);
    yyjson_mut_val *root;
    yyjson_mut_doc *d = obj(&root);
    yyjson_mut_val *a = yyjson_mut_obj_add_arr(d, root, "list");
    for (int i = n - 1; i >= 0; i--) {
        const yr_task_info *x = &l[i];
        yyjson_mut_val *o = yyjson_mut_arr_add_obj(d, a);
        I("id", x->id); B("out", x->out); I("state", x->state); I("held", x->held); I("why", x->why); S("name", x->name); S("dir", x->dir);
        I("sources", x->sources); I("bytes", x->bytes); I("all", x->bytes_all); I("failed", x->failed); I("conflicts", x->conflicts); I("rate", x->rate);
    }
    return json(e, d);
}
/* 0 pause, 1 go on, 2 stop, 3 answer with arg, 4 the ended ones off the list */
F(void, taskDo)(JNIEnv *e, jclass k, jlong h, jint what, jint id, jint arg) {
    yr_tasks *t = yr_viewer_tasks(yr_phone_viewer(PH(h)->p));
    if (what == 0 || what == 1) yr_tasks_pause(t, (uint32_t)id, what == 0);
    else if (what == 2) yr_tasks_stop(t, (uint32_t)id, YR_TW_REFUSED);
    else if (what == 3) yr_tasks_answer(t, (uint32_t)id, (uint8_t)arg);
    else yr_tasks_forget(t, 0);
}
F(jbyteArray, join)(JNIEnv *e, jclass k, jbyteArray dir, jbyteArray name) {
    char *d = str(e, dir), *n = str(e, name);
    size_t cap = strlen(d) + strlen(n) + 2;
    char *b = malloc(cap);
    if (!b) abort();
    yr_fs_join(b, cap, d, n);
    jbyteArray r = bytes(e, b, strlen(b));
    free(b); free(d); free(n);
    return r;
}
F(jbyteArray, base)(JNIEnv *e, jclass k, jbyteArray path) {
    char *p = str(e, path);
    const char *b = yr_fs_base(p);
    jbyteArray r = bytes(e, b, strlen(b));
    free(p);
    return r;
}

/* ---- terminals ---- */

F(jint, termOpen)(JNIEnv *e, jclass k, jlong h, jint cols, jint rows) { return (jint)yr_viewer_term_open(yr_phone_viewer(PH(h)->p), cols, rows, 0); }
F(void, termType)(JNIEnv *e, jclass k, jlong h, jint term, jbyteArray data) {
    jsize n = (*e)->GetArrayLength(e, data);
    char *b = str(e, data);
    yr_viewer_term_type(yr_phone_viewer(PH(h)->p), (uint32_t)term, b, (size_t)n);
    free(b);
}
F(void, termSize)(JNIEnv *e, jclass k, jlong h, jint term, jint cols, jint rows) { yr_viewer_term_size(yr_phone_viewer(PH(h)->p), (uint32_t)term, cols, rows); }
F(void, termAck)(JNIEnv *e, jclass k, jlong h, jint term, jint n) { yr_viewer_term_ack(yr_phone_viewer(PH(h)->p), (uint32_t)term, (size_t)n); }
F(void, termClose)(JNIEnv *e, jclass k, jlong h, jint term) { yr_viewer_term_close(yr_phone_viewer(PH(h)->p), (uint32_t)term); }
