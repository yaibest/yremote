#include "painter.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <android/hardware_buffer.h>
#include <android/log.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "yremote/os/time.h"
#include "yremote/os/video.h"

#define KEPT 128           /* figures kept, the last ones */
#define SHOWN 8            /* pictures given to the screen whose time on the glass is not known yet: more, the oldest is forgotten */
#define LOG(...) __android_log_print(ANDROID_LOG_WARN, "yremote", __VA_ARGS__)

typedef struct { double v[KEPT]; int n; } ring;
typedef struct { EGLuint64KHR id; uint64_t decoded; double input_ms; } shown;

struct painter {
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t work, done;
    /* under lock */
    ANativeWindow *win;            /* wanted */
    bool win_new, quit, dirty;
    yr_vpic next;
    yr_pic_meta meta;
    float at[4];
    ring show, input;
    /* the thread's */
    EGLDisplay dpy;
    EGLConfig cfg;
    EGLContext ctx;
    EGLSurface srf;
    ANativeWindow *cur_win;
    yr_vpic cur, old;              /* drawn; and the one before: the GPU may still be reading it */
    EGLImageKHR img;
    GLuint prog, tex;
    GLint u_at, u_uv;
    bool stamps;                   /* the system says when a frame was on the glass, by these: */
    PFNEGLGETNEXTFRAMEIDANDROIDPROC next_id;
    PFNEGLGETFRAMETIMESTAMPSANDROIDPROC times;
    PFNEGLGETFRAMETIMESTAMPSUPPORTEDANDROIDPROC knows;
    shown out[SHOWN];
    int nout;
};

static void add(ring *r, double x) { r->v[r->n++ % KEPT] = x; }
static int by_size(const void *a, const void *b) { double d = *(const double *)a - *(const double *)b; return d < 0 ? -1 : d > 0; }
static double middle(const ring *r) {
    double v[KEPT];
    int n = r->n < KEPT ? r->n : KEPT;
    if (!n) return 0;
    memcpy(v, r->v, (size_t)n * sizeof v[0]);
    qsort(v, (size_t)n, sizeof v[0], by_size);
    return v[n / 2];
}

static GLuint shader(GLenum kind, const char *src) {
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char why[256] = ""; glGetShaderInfoLog(s, sizeof why, NULL, why); LOG("shader: %s", why); }
    return s;
}

static bool egl_start(painter *p) {
    p->dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(p->dpy, NULL, NULL)) return false;
    const EGLint want[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    EGLint n = 0;
    if (!eglChooseConfig(p->dpy, want, &p->cfg, 1, &n) || n < 1) return false;
    const EGLint v2[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    p->ctx = eglCreateContext(p->dpy, p->cfg, EGL_NO_CONTEXT, v2);
    const char *x = eglQueryString(p->dpy, EGL_EXTENSIONS);
    if (x && strstr(x, "EGL_ANDROID_get_frame_timestamps")) {
        p->next_id = (PFNEGLGETNEXTFRAMEIDANDROIDPROC)eglGetProcAddress("eglGetNextFrameIdANDROID");
        p->times = (PFNEGLGETFRAMETIMESTAMPSANDROIDPROC)eglGetProcAddress("eglGetFrameTimestampsANDROID");
        p->knows = (PFNEGLGETFRAMETIMESTAMPSUPPORTEDANDROIDPROC)eglGetProcAddress("eglGetFrameTimestampSupportedANDROID");
    }
    return p->ctx != EGL_NO_CONTEXT;
}

static void gl_start(painter *p) {     /* (once, with the first surface: a context is current) */
    if (p->prog) return;
    p->prog = glCreateProgram();
    glAttachShader(p->prog, shader(GL_VERTEX_SHADER,
        "attribute vec2 c; uniform vec4 at; uniform vec2 uv; varying vec2 t;\n"
        "void main() { t = c * uv; gl_Position = vec4(mix(at.xy, at.zw, c), 0.0, 1.0); }"));
    glAttachShader(p->prog, shader(GL_FRAGMENT_SHADER,
        "#extension GL_OES_EGL_image_external : require\n"
        "precision mediump float; varying highp vec2 t; uniform samplerExternalOES s;\n"
        "void main() { gl_FragColor = vec4(texture2D(s, t).rgb, 1.0); }"));
    glBindAttribLocation(p->prog, 0, "c");
    glLinkProgram(p->prog);
    glUseProgram(p->prog);
    p->u_at = glGetUniformLocation(p->prog, "at");
    p->u_uv = glGetUniformLocation(p->prog, "uv");
    static const GLfloat corners[] = { 0, 0, 1, 0, 0, 1, 1, 1 };
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, corners);
    glEnableVertexAttribArray(0);
    glGenTextures(1, &p->tex);
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, p->tex);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glClearColor(0, 0, 0, 1);
}

static void surface_set(painter *p, ANativeWindow *w) {
    if (p->srf != EGL_NO_SURFACE) {
        eglMakeCurrent(p->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroySurface(p->dpy, p->srf);
        p->srf = EGL_NO_SURFACE;
    }
    if (p->cur_win) { ANativeWindow_release(p->cur_win); p->cur_win = NULL; }
    p->nout = 0;
    if (!w) return;
    p->cur_win = w;
    p->srf = eglCreateWindowSurface(p->dpy, p->cfg, w, NULL);
    if (p->srf == EGL_NO_SURFACE || !eglMakeCurrent(p->dpy, p->srf, p->srf, p->ctx)) { LOG("no surface: %x", eglGetError()); return; }
    eglSwapInterval(p->dpy, 0);     /* (the newest frame at the next refresh, never a wait here for the one before) */
    p->stamps = p->next_id && p->times && p->knows && p->knows(p->dpy, p->srf, EGL_DISPLAY_PRESENT_TIME_ANDROID);
    if (p->stamps) eglSurfaceAttrib(p->dpy, p->srf, EGL_TIMESTAMPS_ANDROID, EGL_TRUE);
    gl_start(p);
}

static void take(painter *p, yr_vpic pic) {
    if (p->old.image) yr_vdec_release(&p->old);
    p->old = p->cur;
    p->cur = pic;
}

static bool bind(painter *p) {     /* the picture as the texture (again after another surface: the context is the same) */
    AHardwareBuffer *hb = yr_vpic_native(&p->cur);
    if (!hb) return false;
    const EGLint keep[] = { EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE };
    EGLImageKHR img = eglCreateImageKHR(p->dpy, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, eglGetNativeClientBufferANDROID(hb), keep);
    if (img == EGL_NO_IMAGE_KHR) return false;
    glEGLImageTargetTexture2DOES(GL_TEXTURE_EXTERNAL_OES, img);
    if (p->img != EGL_NO_IMAGE_KHR) eglDestroyImageKHR(p->dpy, p->img);
    p->img = img;
    AHardwareBuffer_Desc d;
    AHardwareBuffer_describe(hb, &d);     /* (the picture is its top left: a decoder's buffers end at a multiple of 16) */
    glUniform2f(p->u_uv, (float)p->cur.w / (float)d.width, (float)p->cur.h / (float)d.height);
    return true;
}

/* which of the frames given are on the glass by now */
static void landed(painter *p) {
    int k = 0;
    for (int i = 0; i < p->nout; i++) {
        EGLint what = EGL_DISPLAY_PRESENT_TIME_ANDROID;
        EGLnsecsANDROID t = 0;
        shown s = p->out[i];
        bool ok = p->times(p->dpy, p->srf, s.id, 1, &what, &t);
        if (ok && t == EGL_TIMESTAMP_PENDING_ANDROID) { p->out[k++] = s; continue; }
        if (!ok || t <= 0 || (uint64_t)t / 1000 < s.decoded) continue;     /* (forgotten already, or never shown) */
        double ms = (double)((uint64_t)t / 1000 - s.decoded) / 1000.0;
        pthread_mutex_lock(&p->lock);
        add(&p->show, ms);
        if (s.input_ms > 0) add(&p->input, s.input_ms + ms);
        pthread_mutex_unlock(&p->lock);
    }
    p->nout = k;
}

static void draw(painter *p, const float at[4], const yr_pic_meta *fresh) {
    EGLint w = 0, h = 0;
    eglQuerySurface(p->dpy, p->srf, EGL_WIDTH, &w);
    eglQuerySurface(p->dpy, p->srf, EGL_HEIGHT, &h);
    if (w <= 0 || h <= 0) return;
    glViewport(0, 0, w, h);
    glClear(GL_COLOR_BUFFER_BIT);
    if (p->cur.image) {
        float fw = (float)w, fh = (float)h;
        glUniform4f(p->u_at, at[0] / fw * 2 - 1, 1 - at[1] / fh * 2, (at[0] + at[2]) / fw * 2 - 1, 1 - (at[1] + at[3]) / fh * 2);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    shown s = { 0, fresh ? fresh->t_decoded : 0, fresh ? fresh->input_ms : 0 };
    bool id = p->stamps && fresh && p->next_id(p->dpy, p->srf, &s.id);
    if (!eglSwapBuffers(p->dpy, p->srf)) return;     /* (the surface is on its way out) */
    if (id) {
        if (p->nout == SHOWN) memmove(p->out, p->out + 1, (size_t)--p->nout * sizeof p->out[0]);
        p->out[p->nout++] = s;
    } else if (fresh && !p->stamps) {     /* (no such news: when it was given to the screen) */
        glFinish();
        double ms = (double)(yr_now_us() - s.decoded) / 1000.0;
        pthread_mutex_lock(&p->lock);
        add(&p->show, ms);
        if (s.input_ms > 0) add(&p->input, s.input_ms + ms);
        pthread_mutex_unlock(&p->lock);
    }
}

static void *run(void *u) {
    painter *p = u;
    pthread_setname_np(pthread_self(), "yremote-paint");
    bool egl = egl_start(p), pic = false;
    if (!egl) LOG("no EGL: %x", eglGetError());
    pthread_mutex_lock(&p->lock);
    for (;;) {
        while (!p->quit && !p->win_new && !p->dirty) pthread_cond_wait(&p->work, &p->lock);
        if (p->quit) break;
        if (p->win_new) {
            ANativeWindow *w = p->win;
            p->win = NULL;
            pthread_mutex_unlock(&p->lock);
            if (egl) surface_set(p, w);
            else if (w) ANativeWindow_release(w);
            pthread_mutex_lock(&p->lock);
            p->win_new = false;
            p->dirty = w != NULL;
            pthread_cond_broadcast(&p->done);
            continue;
        }
        p->dirty = false;
        yr_vpic next = p->next;
        yr_pic_meta m = p->meta;
        float at[4];
        memcpy(at, p->at, sizeof at);
        memset(&p->next, 0, sizeof p->next);
        pthread_mutex_unlock(&p->lock);
        bool fresh = next.image != NULL;
        if (fresh) { take(p, next); pic = false; }
        if (p->srf != EGL_NO_SURFACE) {
            if (p->cur.image && !pic) pic = bind(p);
            draw(p, at, fresh ? &m : NULL);
            if (p->nout) landed(p);
        }
        pthread_mutex_lock(&p->lock);
    }
    pthread_mutex_unlock(&p->lock);
    if (egl) {
        surface_set(p, NULL);
        if (p->img != EGL_NO_IMAGE_KHR) eglDestroyImageKHR(p->dpy, p->img);
        eglDestroyContext(p->dpy, p->ctx);     /* (its texture and program go with it; the display is the process's) */
        eglReleaseThread();
    }
    if (p->old.image) yr_vdec_release(&p->old);
    if (p->cur.image) yr_vdec_release(&p->cur);
    return NULL;
}

painter *painter_new(void) {
    painter *p = calloc(1, sizeof *p);
    if (!p) abort();
    pthread_mutex_init(&p->lock, NULL);
    pthread_cond_init(&p->work, NULL);
    pthread_cond_init(&p->done, NULL);
    p->srf = EGL_NO_SURFACE;
    p->img = EGL_NO_IMAGE_KHR;
    pthread_create(&p->thread, NULL, run, p);
    return p;
}

void painter_free(painter *p) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    p->quit = true;
    pthread_cond_signal(&p->work);
    pthread_mutex_unlock(&p->lock);
    pthread_join(p->thread, NULL);
    if (p->win) ANativeWindow_release(p->win);
    if (p->next.image) yr_vdec_release(&p->next);
    pthread_cond_destroy(&p->work);
    pthread_cond_destroy(&p->done);
    pthread_mutex_destroy(&p->lock);
    free(p);
}

void painter_surface(painter *p, ANativeWindow *w) {
    pthread_mutex_lock(&p->lock);
    if (p->win) ANativeWindow_release(p->win);
    p->win = w;
    p->win_new = true;
    pthread_cond_signal(&p->work);
    while (p->win_new) pthread_cond_wait(&p->done, &p->lock);
    pthread_mutex_unlock(&p->lock);
}

void painter_show(painter *p, yr_vpic *pic, const yr_pic_meta *m, const float at[4]) {
    yr_vpic old = { 0 };
    pthread_mutex_lock(&p->lock);
    if (pic) {
        old = p->next;
        p->next = *pic;
        p->meta = *m;
        pic->image = NULL;
    }
    if (pic || memcmp(at, p->at, sizeof p->at)) {
        memcpy(p->at, at, sizeof p->at);
        p->dirty = true;
        pthread_cond_signal(&p->work);
    }
    pthread_mutex_unlock(&p->lock);
    if (old.image) yr_vdec_release(&old);
}

void painter_figures(painter *p, double *show, double *input) {
    pthread_mutex_lock(&p->lock);
    *show = middle(&p->show);
    *input = middle(&p->input);
    pthread_mutex_unlock(&p->lock);
}
