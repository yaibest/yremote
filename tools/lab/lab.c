/* yremote-lab: the batch 1 experiments over the real host and viewer engines.
 *
 *   yremote-lab host  [--port 7200 --key K | --platform cfg.json] [--src synth|screen] [--size 1920x1080] [--fps 60]
 *                     [--grant-only] [--grant T1,T2 (one-time grants, hex)] [--psk HEX (over --key; view too)]
 *                     [--motion 1] [--fec -1|0|1] [--seconds N] [--dir D] [--relays-only]
 *   yremote-lab view  [--connect 127.0.0.1:7200 --key K | --platform cfg.json --number N [--code C]] [--seconds N]
 *                     [--dir D] [--same-clock] [--relays-only] [--display-at T:N (another display T s after live)] [--area WxH]
 *                     [--mode-at T:WxH[:D] (that resolution there T s after live, on display D or the one shown; 0x0 its own)]
 *   yremote-lab desk  --port 7270 --key K [--platform cfg.json] [--ttl S] [--dir D]: service/granted.h on the synthetic
 *                     screen, its messages a line each on standard input and output (grants.c; yremote-kit's grant-server.py)
 *   yremote-lab grants --port 7270 [--platform cfg.json [--login NAME:PASSWORD]] --dir D: the grants checked (grants.c)
 *   yremote-lab netem --listen 7201 --to 7200 [--to-ip 192.168.1.2] [--lan] [--loss 2] [--delay 40] [--jitter 10] [--rate 20]
 *
 * A line every 2 s and a summary at the end; --same-clock (host and viewer on one machine): capture -> decoded too. */
#include "lab.h"
#include "app/ident.h"
#include "yremote/service/user_host.h"
#include "yremote/base/yrutil.h"
#include "yremote/host/source.h"
#include "yremote/proto/policy.h"
#include "yremote/session/auth.h"
#include "yremote/session/node.h"
#include "yremote/os/net.h"
#include "yremote/os/files.h"
#include "yremote/viewer/viewer.h"
#include "yremote/service/service.h"
#include "yremote/service/conf.h"
#include "yremote/os/inject.h"
#include "yremote/os/person.h"
#include "yremote/os/spawn.h"
#include "yremote/os/mark.h"
#include "yremote/os/audio.h"
#include <math.h>
#include "yremote/os/clipboard.h"
#include "yremote/os/cursor.h"
#include "yremote/os/time.h"
#include "yremote/os/wol.h"
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>

static const char *path_name(int p) {
    return p == YR_PATH_P2P ? "p2p" : p == YR_PATH_UDP_RELAY ? "udp-relay" : p == YR_PATH_WS_RELAY ? "ws-relay" : "-";
}
static const char *tier_name(int t) {
    return t == YR_TIER_STANDARD ? "standard" : t == YR_TIER_RELAY ? "relay" : t == YR_TIER_FLOOR ? "floor" : "min";
}

static char *read_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *buf = yb_malloc(65537);
    *n = fread(buf, 1, 65536, f);
    buf[*n] = 0;
    fclose(f);
    return buf;
}

static void node_common(const lab_opts *o, yr_node_cfg *nc, uint8_t psk[32], char **platform, size_t *plen) {
    memset(nc, 0, sizeof *nc);
    yr_mkdir(o->dir);
    nc->data_dir = o->dir;
    nc->relays_only = o->relays_only;
    nc->app_name = "yremote-lab";
    nc->serial_tag = "lab";   /* (a host on the platform: a number of the lab's, never this computer's YRemote's) */
    nc->serial_test = true;
    yr_node_psk_from(o->key, psk);
    if (o->psk && !yr_hex_get(o->psk, strlen(o->psk), psk, 32)) { fprintf(stderr, "lab: --psk: not 64 hex digits\n"); exit(2); }
    *platform = NULL;
    if (o->platform) {
        *platform = read_file(o->platform, plen);
        if (!*platform) { fprintf(stderr, "lab: cannot read %s\n", o->platform); exit(2); }
        nc->platform_json = *platform;
        nc->platform_len = *plen;
    }
}

/* ---- host ---- */

#ifndef _WIN32
#include <signal.h>
static volatile sig_atomic_t host_stop;   /* SIGTERM (run.sh's kill): the last lines printed, then out */
static void host_on_term(int sig) { (void)sig; host_stop = 1; }
#endif

static void file_ev(void *u, const yr_xfer_ev *e) {
    const char *who = u;
    if (e->kind == YR_XFER_SENDING || e->kind == YR_XFER_RECEIVING) return;
    printf("%s: file %s %s %s (%llu of %llu bytes)%s%s\n", who, e->out ? "out" : "in",
           e->kind == YR_XFER_FAILED ? "FAILED" : e->kind == YR_XFER_SENT ? "sent" : "received", e->name ? e->name : "",
           (unsigned long long)e->done, (unsigned long long)e->total, e->why ? ": " : "", e->why ? e->why : "");
    fflush(stdout);
}

static unsigned decide_all(void *u, const yr_hello *h, const yr_caller *who) {
    (void)u;
    fprintf(stderr, "lab host: %s (%s) asks for %#x: granted\n", who->name, h->name, h->want);
    return YR_PERM_VIEW | (h->want & (YR_PERM_CONTROL | YR_PERM_CLIP | YR_PERM_FILE | YR_PERM_AUDIO));
}

static uint64_t inputs_got;
/* sent (the viewer's ms, the same clock on one machine) -> injected here, moves and buttons apart (plans/09 S2) */
#define INJ_N 20000
static float inj_move[INJ_N], inj_button[INJ_N];
static int ninj_move, ninj_button;
static uv_mutex_t inj_lock;
static void log_inject(void *u, const yr_input *e) {
    (void)u;
    if (inputs_got++ < 5) fprintf(stderr, "lab host: input %u type %u usage %#x down %u\n", e->seq, e->type, e->usage, e->down);
    if (getenv("YREMOTE_LAB_LOG_KEYS")) {   /* (every key and text to be injected, in order: keys-check.sh) */
        if (e->type == YR_IN_KEY) fprintf(stderr, "lab host: key %02x %s mods %02x caps %s\n", e->usage, e->down ? "down" : "up", e->mods,
                                          !(e->locks & YR_LOCK_CAPS_KNOWN) ? "?" : e->locks & YR_LOCK_CAPS ? "on" : "off");
        if (e->type == YR_IN_TEXT) fprintf(stderr, "lab host: text %.*s\n", (int)e->text_len, e->text);
    }
    if (getenv("YREMOTE_LAB_LOG_POINTS")) {   /* (every move and click, and the display it falls on: displays-check.sh, point-check.sh) */
        if (e->type == YR_IN_MOVE) fprintf(stderr, "lab host: point move on %u at %u,%u\n", e->display, e->x, e->y);
        if (e->type == YR_IN_BUTTON) fprintf(stderr, "lab host: point %s on %u at %u,%u button %u\n", e->down ? "down" : "up", e->display, e->x, e->y, e->button);
        if (e->type == YR_IN_WHEEL) fprintf(stderr, "lab host: point wheel %d,%d %s\n", e->dx, e->dy, e->precise ? "fine" : "notches");
    }
    float d = (float)(uint32_t)((uint32_t)(yr_now_us() / 1000) - e->ms);
    uv_mutex_lock(&inj_lock);
    if (e->type == YR_IN_MOVE && ninj_move < INJ_N) inj_move[ninj_move++] = d;
    if (e->type == YR_IN_BUTTON && ninj_button < INJ_N) inj_button[ninj_button++] = d;
    uv_mutex_unlock(&inj_lock);
}
void lab_synth_wheel(int dy);   /* synth.c */
static bool log_inputs, real_inject;
static void lab_inject(void *u, const yr_input *e) {   /* (the synthetic editor scrolls by the viewer's wheel: motion 3) */
    if (e->type == YR_IN_WHEEL && !e->precise) lab_synth_wheel(e->dy);
    if (log_inputs) log_inject(u, e);
    if (!real_inject) return;   /* (--inject: into this computer, as the session process does: a test machine's desktop) */
    yr_host_inject(e);
}

static int cmpf_h(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}
static void inj_print(const char *name, float *v, int n) {
    if (!n) { printf("lab host: %s: none injected\n", name); return; }
    qsort(v, (size_t)n, sizeof v[0], cmpf_h);
    printf("lab host: %-8s sent -> injected n=%d p50 %.1f p95 %.1f p99 %.1f max %.1f ms\n", name, n, v[n / 2],
           v[(int)(n * 0.95)], v[(int)(n * 0.99)], v[n - 1]);
}

int lab_host(const lab_opts *o) {
    yr_host_cfg c;
    memset(&c, 0, sizeof c);
    uint8_t psk[32];
    char *platform;
    size_t plen = 0;
    node_common(o, &c.node, psk, &platform, &plen);
    c.node.direct_port = (uint16_t)o->port;
    c.node.psk = psk;
    c.name = getenv("YREMOTE_LAB_NAME") ? getenv("YREMOTE_LAB_NAME") : "lab host";
    c.source = o->src && !strcmp(o->src, "screen") ? yr_source_screen()
             : o->src && strchr(o->src, '.') ? lab_play_source(o->src, o->w, o->h) : lab_synth_source(o->w, o->h, o->motion);
    c.hooks.decide = decide_all;
    c.hooks.file = file_ev;
    c.hooks.u = "lab host";
    if (o->audio && !(o->src && !strcmp(o->src, "screen"))) c.audio = lab_tone_source();   /* (the screen: the system's sound) */
    c.files_dir = o->files_dir;
    static char logp[1100];
    yb_snprintf(logp, sizeof logp, "%s/records.jsonl", o->dir);
    yr_records *rec = yr_records_open(logp);
    c.records = rec;
    c.mark = o->mark;
    if (o->password) {
        c.access.has_password = true;
        yr_random(c.access.pw_salt, sizeof c.access.pw_salt);
        yr_pw_key(o->password, strlen(o->password), c.access.pw_salt, c.access.pw_key);
    }
    static char limits[1100];
    yb_snprintf(limits, sizeof limits, "%s/access-limits", o->dir);
    c.limits_path = limits;
    c.access.tools = o->tools;
    c.access.fwd_lan = o->fwd_lan;
    if (o->privacy) c.privacy = lab_privacy(o->privacy, o->dir);
    if (o->power) c.power = lab_power(o->dir);
    log_inputs = o->log_input;
    real_inject = o->inject;
    c.hooks.inject = lab_inject;
    if (o->log_input) uv_mutex_init(&inj_lock);
    c.max_fps = (uint16_t)o->fps;
    c.fec = o->fec;
    c.grant_only = o->grant_only;
    char err[256] = "";
    yr_host *h = yr_host_open(&c, err, sizeof err);
    if (!h) { fprintf(stderr, "lab host: %s\n", err); return 2; }
    for (const char *g = o->grant; g && *g;) {   /* (--grant T1,T2: each a grant of everything, for any key, 60 s) */
        const char *end = strchr(g, ',');
        size_t len = end ? (size_t)(end - g) : strlen(g);
        yr_grant gr;
        memset(&gr, 0, sizeof gr);
        if (yr_hex_get(g, len, gr.token, sizeof gr.token)) {
            gr.perms = YR_PERM_ALL;
            gr.expires_us = yr_now_us() + YR_GRANT_TTL_S * 1000000ull;
            yr_host_grant(h, &gr);
        } else fprintf(stderr, "lab host: --grant: not 64 hex digits\n");
        g = end ? end + 1 : g + len;
    }
    if (o->platform) {
        for (int i = 0; i < 300; i++) {   /* (enrolment and login: up to 30 s) */
            bool online = false;
            uint64_t num = yr_node_number(yr_host_node(h), &online);
            if (num && online) {
                char pw[160] = "";
                if (getenv("YREMOTE_LAB_CODE")) yr_node_pairing_set(yr_host_node(h), getenv("YREMOTE_LAB_CODE"));
                yr_node_pairing_get(yr_host_node(h), pw, sizeof pw);
                fprintf(stderr, "lab host: on the platform as %llu, pairing password %s\n", (unsigned long long)num, pw);
                break;
            }
            yr_sleep_us(100000);
        }
    } else fprintf(stderr, "lab host: %s %dx%d @%d, listening on udp %d\n", c.source->start ? o->src : "", o->w, o->h, o->fps, o->port);
    uint64_t t0 = yr_now_us(), last = t0, lb = 0, lf = 0;
    uint32_t sent_id = 0;
    const char *revoke = o->revoke;
    bool said_bye = false;
#ifndef _WIN32
    signal(SIGTERM, host_on_term);
#endif
    for (;;) {
        yr_mark_pump(250);
#ifndef _WIN32
        bool stopping = host_stop;
#else
        bool stopping = false;
#endif
        if (o->send && !sent_id) {   /* (a file to the first viewer with files granted, once there is one) */
            sent_id = yr_host_send_file(h, o->send);
            if (sent_id) fprintf(stderr, "lab host: sending %s\n", o->send);
        }
        uint64_t now = yr_now_us();
        double at;
        unsigned mask;
        if (revoke && *revoke && sscanf(revoke, "%lf:%u", &at, &mask) == 2 && now - t0 >= (uint64_t)(at * 1e6)) {
            yr_host_viewer vs[YR_HOST_CONNS];
            int nv = yr_host_viewers(h, vs, YR_HOST_CONNS);
            for (int i = 0; i < nv; i++) yr_host_revoke(h, vs[i].slot, mask);
            printf("lab host: took back %#x at %llu inputs\n", mask, (unsigned long long)inputs_got);
            fflush(stdout);
            revoke = strchr(revoke, ',');
            if (revoke) revoke++;
        }
        if (o->bye > 0 && !said_bye && now - t0 >= (uint64_t)(o->bye * 1e6)) {
            yr_host_viewer vs[YR_HOST_CONNS];
            int nv = yr_host_viewers(h, vs, YR_HOST_CONNS);
            for (int i = 0; i < nv; i++) yr_host_drop(h, vs[i].slot);
            said_bye = nv > 0;
        }
        if (now - last >= 2000000u || stopping) {
            yr_host_stats s;
            yr_host_stats_get(h, &s);
            double dt = (double)(now - last) / 1e6;
            if (s.viewers && !stopping)
                printf("host %5.1fs %-9s rtt %3d %-8s %5.1f fps %6.2f Mbit/s  enc %5u kbps (target %5u) fps<=%u cap %uK  "
                       "one-way p50 %5.1f max %5.1f  encode %4.1f  keys %llu refresh %llu  losses %llu busy %llu "
                       "dropped %u fec %u\n",
                       (double)(now - t0) / 1e6, path_name(s.path), s.rtt_ms, tier_name(s.tier), (double)(s.frames - lf) / dt,
                       (double)(s.bytes - lb) * 8 / dt / 1e6, s.kbps, s.target_kbps, s.fps_cap, s.frame_cap / 1024,
                       s.oneway_p50, s.oneway_max, s.encode_p50, (unsigned long long)s.keys, (unsigned long long)s.refreshes,
                       (unsigned long long)s.losses_told, (unsigned long long)s.busy, s.libnpf_dropped, s.fec_recovered);
            /* the bytes each stream sent so far (plans/09 B1: the wire's is netem's "bytes out") */
            printf("host bytes: video %llu, sound %llu (%llu silent frames not sent), pointer %llu\n", (unsigned long long)s.video_bytes,
                   (unsigned long long)s.audio_bytes, (unsigned long long)s.audio_skipped, (unsigned long long)s.cursor_bytes);
            if (s.tx.total)
                printf("host tx: total %llu payload %llu retrans %llu fec %llu probe %llu headers %llu padding %llu\n",
                       (unsigned long long)s.tx.total, (unsigned long long)s.tx.payload, (unsigned long long)s.tx.retrans,
                       (unsigned long long)s.tx.fec, (unsigned long long)s.tx.probe, (unsigned long long)s.tx.headers,
                       (unsigned long long)s.tx.padding);
            fflush(stdout);
            last = now;
            lb = s.bytes;
            lf = s.frames;
        }
        if (stopping || (o->seconds && now - t0 > (uint64_t)o->seconds * 1000000u)) break;
    }
    if (o->log_input) {
        uv_mutex_lock(&inj_lock);
        inj_print("moves", inj_move, ninj_move);
        inj_print("buttons", inj_button, ninj_button);
        uv_mutex_unlock(&inj_lock);
        fflush(stdout);
    }
    yr_host_close(h);
    yr_records_close(rec);
    if (o->log_input) fprintf(stderr, "lab host: %llu inputs\n", (unsigned long long)inputs_got);
    free(platform);
    return 0;
}

/* ---- view ---- */

#define SAMPLES 200000
#define BSAMPLES 20000
typedef struct {
    float *total, *decode;
    uint32_t *frame;
    uint64_t *t_dec;
    int n;
    uint64_t b_t[BSAMPLES], b_bytes[BSAMPLES];   /* (the caller's thread only) */
    int nb;
    uv_mutex_t lock;
    bool same_clock;
} vstats;
static vstats VS;

static void on_picture(void *u, yr_vpic *pic, const yr_pic_meta *m) {
    (void)u;
    static uint16_t lw, lh;   /* (the decoder's thread) a new picture size: printed (displays-check.sh reads it) */
    if (pic->w != lw || pic->h != lh) { lw = pic->w; lh = pic->h; printf("lab view: picture %ux%u\n", lw, lh); fflush(stdout); }
    uv_mutex_lock(&VS.lock);
    if (VS.n < SAMPLES) {
        VS.decode[VS.n] = (float)((double)(m->t_decoded - m->t_recv) / 1000.0);
        VS.total[VS.n] = VS.same_clock ? (float)((double)(m->t_decoded - m->t_capture_host) / 1000.0) : 0;
        VS.frame[VS.n] = m->frame;
        VS.t_dec[VS.n] = m->t_decoded;
        VS.n++;
    }
    uv_mutex_unlock(&VS.lock);
    /* YREMOTE_LAB_DUMP=<dir>: every 15th picture as <dir>/f<n>.ppm (RGB), at most 40: what the viewer saw */
    static unsigned seen, dumped;
    const char *dd = getenv("YREMOTE_LAB_DUMP");
    int every = getenv("YREMOTE_LAB_DUMP_EVERY") ? atoi(getenv("YREMOTE_LAB_DUMP_EVERY")) : 15;
    unsigned most = getenv("YREMOTE_LAB_DUMP_MAX") ? (unsigned)atoi(getenv("YREMOTE_LAB_DUMP_MAX")) : 40;
    if (dd && seen++ % (unsigned)(every > 0 ? every : 15) == 0 && dumped < most) {
        size_t cap = (size_t)pic->w * pic->h * 4;
        uint8_t *px = malloc(cap);
        if (px && yr_vpic_rgba(pic, px, cap)) {
            char path[1100];
            yb_snprintf(path, sizeof path, "%s/f%03u.ppm", dd, dumped++);
            FILE *f = fopen(path, "wb");
            if (f) {
                fprintf(f, "P6 %u %u 255\n", pic->w, pic->h);
                for (size_t i = 0; i < (size_t)pic->w * pic->h; i++) fwrite(px + i * 4, 1, 3, f);
                fclose(f);
            }
        }
        free(px);
    }
    if (lab_pages_picture(pic, m->t_capture_host, m->t_decoded)) return;   /* (--motion 5: kept there) */
    yr_vdec_release(pic);
}

static yr_viewer *VIEWER;
static void on_displays(void *u) {
    (void)u;
    yr_display d[YR_DISPLAYS_MAX];
    int cur = 0, n = VIEWER ? yr_viewer_displays(VIEWER, d, YR_DISPLAYS_MAX, &cur) : 0;
    printf("lab view: displays %d, showing %d\n", n, cur);
    for (int i = 0; VIEWER && i < n; i++) {   /* (their resolutions: dmode-check.sh) */
        yr_dmodes m;
        if (yr_viewer_dmodes(VIEWER, i, &m))
            printf("lab view: display %d at %ux%u, its own %ux%u%s, %d to choose from\n", i, m.now.w, m.now.h, m.own.w, m.own.h, m.set ? ", set" : "", m.n);
    }
    fflush(stdout);
}

static void on_state(void *u, int st, const char *why) {
    (void)u;
    fprintf(stderr, "lab view: state %d %s\n", st, why ? why : "");
}

static void on_perms(void *u, unsigned grant) {
    (void)u;
    printf("lab view: granted %#x\n", grant);
    fflush(stdout);
}

static int cmpf(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

static void print_pct(const char *name, float *v, int from, int n) {
    int k = n - from;
    if (k <= 0) return;
    float *t = yb_malloc(sizeof(float) * (size_t)k);
    memcpy(t, v + from, sizeof(float) * (size_t)k);
    qsort(t, (size_t)k, sizeof t[0], cmpf);
    printf("  %-20s n=%-6d p50 %7.2f  p95 %7.2f  p99 %7.2f  max %7.2f ms\n", name, k, t[k / 2], t[(int)(k * 0.95)],
           t[(int)(k * 0.99)], t[k - 1]);
    free(t);
}

void lab_fs_reply(void *u, const yr_fs_reply *r);   /* tasks.c */
void lab_term_event(void *u, const yr_term_ev *e);  /* terms.c */
void lab_term_init(void);
bool lab_term_wanted(const lab_opts *o);
bool lab_term_tick(yr_viewer *v, const lab_opts *o);

static void fwd_rules(yr_viewer *v, const char *s) {   /* LOCAL:HOST:PORT[,...] */
    for (int i = 0; s && *s && i < YR_FWD_RULES; i++) {
        yr_fwd_rule r = { .on = true, .local = (uint16_t)atoi(s) };
        const char *e = strchr(s, ','), *h = strchr(s, ':');
        if (!e) e = s + strlen(s);
        const char *p = e;
        while (p > s && *p != ':') p--;   /* (an IPv6 address has some too: the last one) */
        if (!h || p <= h) { fprintf(stderr, "lab view: --fwd LOCAL:HOST:PORT\n"); return; }
        yb_snprintf(r.host, sizeof r.host, "%.*s", (int)(p - h - 1), h + 1);
        r.port = (uint16_t)atoi(p + 1);
        yr_viewer_fwd_set(v, i, &r);
        s = *e ? e + 1 : e;
    }
}
static void fwd_say(yr_viewer *v, bool end) {   /* what changed, or all of it */
    static yr_fwd_looks was;
    yr_fwd_looks l;
    if (!yr_viewer_fwd_look(v, &l)) return;
    static const char *const no[YR_FW_END] = { "", "no such name", "not allowed", "the local network is closed", "a port of its own", "nothing there", "timed out", "too many", "locked", "failed" };
    if (l.up != was.up || l.refused != was.refused) printf("lab view: forwarding %s\n", l.up ? "up" : l.refused == YR_TOOL_DENIED ? "denied" : l.refused == YR_TOOL_LOCKED ? "locked" : l.refused ? "refused" : "down");
    for (int i = 0; i < YR_FWD_RULES; i++) {
        if (l.r[i].state != was.r[i].state) printf("lab view: rule %d %s\n", i, l.r[i].state == YR_FR_ON ? "listens" : l.r[i].state == YR_FR_TAKEN ? "its port is taken" : l.r[i].state ? "failed" : "off");
        if (l.r[i].whys != was.r[i].whys) printf("lab view: rule %d: %s\n", i, no[l.r[i].why]);
        if (end && l.r[i].bytes) printf("lab view: rule %d carried %llu bytes\n", i, (unsigned long long)l.r[i].bytes);
    }
    was = l;
}

int lab_view(const lab_opts *o) {
    yr_viewer_cfg c;
    memset(&c, 0, sizeof c);
    uint8_t psk[32];
    char *platform;
    size_t plen = 0;
    node_common(o, &c.node, psk, &platform, &plen);
    c.direct_host = o->host;
    c.direct_port = (uint16_t)o->port;
    c.psk = psk;
    c.number = o->number;
    c.password = o->code;
    c.name = "lab viewer";
    c.access_password = o->password;
    c.grant = o->grant;
    c.want = YR_PERM_VIEW | YR_PERM_CONTROL | (o->send || o->files_dir ? YR_PERM_FILE : 0);
    c.files_dir = o->files_dir;
    static char via[1100];   /* (through a service's instance: its pipe for windows; "service": by YREMOTE_SERVICE_DIR) */
    if (o->via && !strcmp(o->via, "service")) yr_conf_ui_pipe(via, sizeof via);
    else if (o->via) yb_snprintf(via, sizeof via, "%s", o->via);
    c.node.pipe = o->via ? via : NULL;
    if (o->audio) c.want |= YR_PERM_AUDIO;
    if (lab_tasks_wanted(o)) c.want |= YR_PERM_FS;
    if (lab_term_wanted(o)) { lab_term_init(); c.want |= YR_PERM_TERM; c.hooks.term = lab_term_event; }
    if (o->fwd) c.want |= YR_PERM_FWD;
    if (o->privacy) c.want |= YR_PERM_PRIVACY;
    if (o->power || o->wake) c.want |= YR_PERM_POWER;
    c.no_pic = o->no_pic;
    c.hooks.fs = lab_fs_reply;
    c.play_audio = o->play;
    c.hooks.file = file_ev;
    c.hooks.u = "lab view";
    c.hooks.displays = on_displays;
    c.hooks.picture = on_picture;
    c.hooks.state = on_state;
    c.hooks.perms = on_perms;
    VS.total = yb_calloc(SAMPLES, sizeof(float));
    VS.decode = yb_calloc(SAMPLES, sizeof(float));
    VS.frame = yb_calloc(SAMPLES, sizeof(uint32_t));
    VS.t_dec = yb_calloc(SAMPLES, sizeof(uint64_t));
    VS.same_clock = o->same_clock;
    uv_mutex_init(&VS.lock);
    if (o->motion == 5 && o->same_clock) lab_pages_start(o->w, o->h);
    char err[256] = "";
    yr_viewer *v = yr_viewer_open(&c, err, sizeof err);
    if (!v) { fprintf(stderr, "lab view: %s\n", err); return 2; }
    VIEWER = v;
    fwd_rules(v, o->fwd);
    uint64_t t0 = yr_now_us(), last = t0, t_live = 0;
    int warm = 0;
    uint64_t lb = 0, ld = 0, last_in = 0;
    for (;;) {
        yr_sleep_us(o->input || o->moves || o->wheel || o->term ? 20000 : 100000);
        uint64_t now = yr_now_us();
        if (VS.nb < BSAMPLES && (!VS.nb || now - VS.b_t[VS.nb - 1] >= 100000u)) {   /* (bytes in, every 100 ms) */
            yr_viewer_stats bs;
            yr_viewer_stats_get(v, &bs);
            VS.b_t[VS.nb] = now;
            VS.b_bytes[VS.nb++] = bs.bytes_in;
        }
        static uint64_t wheel_at, first_wheel, hint_at;
        static int wheels;
        if (o->wheel && t_live && now - t_live > 1000000u && now - wheel_at >= 500000u) {   /* (a notch every 0.5 s: two down, two up) */
            yr_input e;
            memset(&e, 0, sizeof e);
            e.type = YR_IN_MOVE;
            e.x = 40000;
            e.y = 30000;
            yr_viewer_input(v, &e);
            memset(&e, 0, sizeof e);
            e.type = YR_IN_WHEEL;
            e.dy = (wheels / 2) % 2 ? 120 : -120;
            yr_viewer_input(v, &e);
            if (!first_wheel) first_wheel = now;
            wheels++;
            wheel_at = now;
        }
        yr_scroll_hint sh;
        if (o->wheel && !hint_at && yr_viewer_scroll_hint(v, &sh)) {
            hint_at = now;
            double want = 54.0 * 65535 / o->h * 16;   /* (synth.c's LAB_WHEEL_PX a notch) */
            printf("lab view: scroll hint after %.2f s (%d wheels): %.1f%% of the display a notch (the synthetic page's: %.1f%%), part y %u h %u\n",
                   (double)(now - first_wheel) / 1e6, wheels, sh.per120 / 16.0 * 100 / 65535, want / 16 * 100 / 65535, sh.y, sh.h);
            fflush(stdout);
        }
        static uint32_t mv_n;
        if (o->moves && t_live) {   /* (a move each loop, 20 ms; a click every 25: plans/09 S2) */
            yr_input e;
            memset(&e, 0, sizeof e);
            e.type = YR_IN_MOVE;
            e.x = (uint16_t)(1000 + (mv_n * 97) % 60000);
            e.y = (uint16_t)(1000 + (mv_n * 53) % 60000);
            yr_viewer_input(v, &e);
            if (mv_n % 25 == 0) {
                memset(&e, 0, sizeof e);
                e.type = YR_IN_BUTTON;
                e.button = YR_BTN_LEFT;
                e.down = (mv_n / 25) & 1;
                yr_viewer_input(v, &e);
            }
            mv_n++;
        } else if (o->input && t_live && now - last_in >= 100000u) {   /* (a key every 100 ms: input to photon) */
            yr_input e;
            memset(&e, 0, sizeof e);
            e.type = YR_IN_KEY;
            e.usage = 0x04;
            e.down = (now / 100000u) & 1;
            yr_viewer_input(v, &e);
            last_in = now;
        }
        if (!t_live && yr_viewer_state(v) == YR_VS_LIVE) {
            t_live = now;
            yr_display d[YR_DISPLAYS_MAX];
            int cur = 0, n = yr_viewer_displays(v, d, YR_DISPLAYS_MAX, &cur);
            printf("lab view: displays %d, showing %d\n", n, cur);
        }
        static bool switched;
        static bool area_told;   /* (--area: the picture area, as a window would say it) */
        static int ask_step;      /* (--ask K[,fps[,444]] at live, then --ask-at T:K at T s: the control center's, plans/11 T4) */
        if (t_live && ask_step == 0 && (o->ask_kbps || o->ask_fps || o->ask_444 || o->ask_mute || o->ask_lock)) {
            yr_view_ask a = { (uint32_t)o->ask_kbps, (uint16_t)o->ask_fps, o->ask_444 ? YR_VIEW_CH_444 : 0, o->ask_mute != 0, o->ask_lock != 0 };
            yr_viewer_ask(v, &a);
            ask_step = 1;
        }
        if (t_live && ask_step < 2 && o->ask_at > 0 && now - t_live > (uint64_t)(o->ask_at * 1e6)) {
            yr_view_ask a = { (uint32_t)o->ask_at_kbps, (uint16_t)o->ask_fps, o->ask_444 ? YR_VIEW_CH_444 : 0, false, false };
            yr_viewer_ask(v, &a);
            printf("lab view: asking at most %d kbit/s now\n", o->ask_at_kbps);
            ask_step = 2;
        }
        if ((o->area_w || o->quality >= 0) && t_live && !area_told) {
            area_told = true;
            if (o->quality >= 0) yr_viewer_mode(v, o->quality);
            if (o->area_w) yr_viewer_size(v, (uint16_t)o->area_w, (uint16_t)o->area_h);
        }
        if (o->display_at > 0 && t_live && !switched && now - t_live > (uint64_t)(o->display_at * 1e6)) {
            switched = true;
            printf("lab view: asking for display %d\n", o->display_to);
            yr_viewer_display(v, o->display_to);
        }
        static bool mode_asked;
        if (o->mode_at > 0 && t_live && !mode_asked && now - t_live > (uint64_t)(o->mode_at * 1e6)) {
            mode_asked = true;
            int cur = o->mode_d;
            if (cur < 0) yr_viewer_displays(v, NULL, 0, &cur);
            printf("lab view: asking for %dx%d on display %d\n", o->mode_w, o->mode_h, cur);
            yr_viewer_dmode(v, cur, (uint16_t)o->mode_w, (uint16_t)o->mode_h);
        }
        if (o->fwd) fwd_say(v, false);
        if (o->privacy) lab_privacy_tick(v);
        lab_keep_tick(v, o, t_live);
        if (t_live && lab_tasks_wanted(o) && lab_tasks_tick(v, o)) break;
        if (t_live && lab_term_wanted(o) && lab_term_tick(v, o)) break;
        static uint32_t file_id;
        if (o->send && t_live && !file_id && now - t_live > 500000u) {   /* (the files channel opens with the answer) */
            file_id = yr_viewer_send_file(v, o->send);
            static bool said;
            if (!file_id && !said) { said = true; fprintf(stderr, "lab view: cannot send %s (no files channel?)\n", o->send); }
        }
        static bool again;
        if (o->send && o->send_again > 0 && t_live && !again && now - t_live > (uint64_t)(o->send_again * 1e6)) {
            again = true;
            if (!yr_viewer_send_file(v, o->send)) fprintf(stderr, "lab view: cannot send %s again\n", o->send);
        }
        if (t_live && !warm && now - t_live > 2000000u) {   /* (the first 2 s: set-up, ramp) */
            uv_mutex_lock(&VS.lock);
            warm = VS.n ? VS.n : 1;
            uv_mutex_unlock(&VS.lock);
        }
        if (now - last >= 2000000u) {
            yr_viewer_stats s;
            yr_viewer_stats_get(v, &s);
            double dt = (double)(now - last) / 1e6;
            printf("view %5.1fs %-9s rtt %3d  %5.1f fps %6.2f Mbit/s  decoded %llu failed %llu skipped %llu losses %llu "
                   "qdrop %llu acks %llu  decode p50 %.1f  sent %llu failed %llu (%d)\n",
                   (double)(now - t0) / 1e6, path_name(s.path), s.rtt_ms, (double)(s.decoded - ld) / dt,
                   (double)(s.bytes_in - lb) * 8 / dt / 1e6, (unsigned long long)s.decoded, (unsigned long long)s.decode_failed,
                   (unsigned long long)s.skipped, (unsigned long long)s.losses_told, (unsigned long long)s.queue_dropped,
                   (unsigned long long)s.ltr_acks, s.decode_p50, (unsigned long long)s.sent,
                   (unsigned long long)s.send_failed, s.send_rc);
            if (o->audio)
                printf("view %5.1fs sound: %llu packets, %llu concealed, level %.3f, latency %.1f ms (queued %d)\n",
                       (double)(now - t0) / 1e6, (unsigned long long)s.audio_packets, (unsigned long long)s.audio_lost,
                       s.audio_rms, s.audio_latency_ms, s.audio_queued_ms);
            fflush(stdout);
            last = now;
            lb = s.bytes_in;
            ld = s.decoded;
        }
        if (o->seconds && t_live && now - t_live > (uint64_t)o->seconds * 1000000u) break;
        if (!t_live && now - t0 > (uint64_t)(o->wait ? o->wait : 60) * 1000000u) { fprintf(stderr, "lab view: not live in time\n"); break; }
        if (yr_viewer_state(v) == YR_VS_REFUSED) break;   /* (refused: nothing more comes) */
    }
    yr_viewer_stats s;
    yr_viewer_stats_get(v, &s);
    if (o->fwd) fwd_say(v, true);
    lab_keep_end(v, o);
    yr_viewer_close(v);
    uv_mutex_lock(&VS.lock);
    printf("\n=== view summary: %s, %llu frames in, %llu decoded, %llu failed, %llu skipped, %llu losses told, %llu decoded "
           "behind (not shown) ===\n",
           path_name(s.path), (unsigned long long)s.frames_in, (unsigned long long)s.decoded,
           (unsigned long long)s.decode_failed, (unsigned long long)s.skipped, (unsigned long long)s.losses_told,
           (unsigned long long)s.caught_up);
    if (o->input)
        printf("  %-20s n=%-6llu p50 %7.2f  max %7.2f ms (the last 128)\n", "input->decoded", (unsigned long long)s.inputs_seen,
               s.input_p50, s.input_max);
    print_pct("received->decoded", VS.decode, warm, VS.n);
    if (VS.same_clock) print_pct("captured->decoded", VS.total, warm, VS.n);
    const char *off = getenv("YREMOTE_LAB_STEPS_OFFSET");   /* (run.sh starts netem 0.5 s before the viewer) */
    lab_meas me = { VS.n, warm < VS.n ? warm : 0, VS.frame, VS.t_dec, VS.total, VS.nb, VS.b_t, VS.b_bytes, t0,
                    off ? atof(off) : 0.5 };
    lab_measures(o, &me);
    uv_mutex_unlock(&VS.lock);
    lab_pages_end();
    free(platform);
    return 0;
}

/* ---- the rate steps (netem's, and the viewer's phases) ---- */

double lab_rate_at(const lab_opts *o, double t) {
    double r = o->rate_mbit;
    for (int i = 0; i < o->nsteps; i++)
        if (t >= o->step_at[i]) r = o->step_rate[i];
    return r;
}

bool lab_steps_parse(lab_opts *o, const char *v) {
    o->nsteps = 0;
    while (*v) {
        char *e;
        double at = strtod(v, &e);
        if (e == v || *e != ':' || o->nsteps == LAB_STEPS_MAX) return false;
        v = e + 1;
        double r = strtod(v, &e);
        if (e == v || r < 0 || (o->nsteps && at <= o->step_at[o->nsteps - 1])) return false;
        o->step_at[o->nsteps] = at;
        o->step_rate[o->nsteps++] = r;
        v = *e == ',' ? e + 1 : e;
        if (*e && *e != ',') return false;
    }
    return o->nsteps > 0;
}

/* ---- main ---- */

/* yremote-lab oscheck: this machine's injection, clipboard and pointer kind, in the person's own session (moves the
 * pointer twice and puts it back; sets the clipboard's text and puts it back). 0 when all worked */
int lab_keycheck(void);   /* keycheck.m, keycheck.c */
static int lab_oscheck(void) {
    int bad = 0;
#ifdef _WIN32
    POINT was;
    GetCursorPos(&was);
    for (int i = 0; i < 2; i++) {
        yr_inj e;
        memset(&e, 0, sizeof e);
        e.kind = YR_INJ_MOVE;
        e.x = e.y = i ? 49152 : 16384;
        int r = yr_inject(&e);
        yr_sleep_us(100000);
        POINT p;
        GetCursorPos(&p);
        HMONITOR m = MonitorFromPoint((POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfo(m, &mi);
        long wx = mi.rcMonitor.left + (long)((mi.rcMonitor.right - mi.rcMonitor.left) * (i ? 0.75 : 0.25));
        long wy = mi.rcMonitor.top + (long)((mi.rcMonitor.bottom - mi.rcMonitor.top) * (i ? 0.75 : 0.25));
        bool ok = r == 0 && labs(p.x - wx) <= 2 && labs(p.y - wy) <= 2;
        printf("oscheck: move to %s: %ld,%ld (wanted %ld,%ld) %s\n", i ? "3/4" : "1/4", p.x, p.y, wx, wy, ok ? "ok" : "FAIL");
        bad += !ok;
    }
    SetCursorPos(was.x, was.y);
#endif
    char old[4096];
    int ol = yr_clip_text(old, sizeof old);
    int64_t c0 = yr_clip_count();
    const char *t = "yremote \xe4\xb8\xad\xe6\x96\x87 check";
    int64_t c1 = yr_clip_set_text(t, strlen(t));
    char back[256];
    int bl = yr_clip_text(back, sizeof back);
    bool cok = c1 != c0 && bl == (int)strlen(t) && !memcmp(back, t, strlen(t));
    printf("oscheck: clipboard round trip %s (count %lld -> %lld)\n", cok ? "ok" : "FAIL", (long long)c0, (long long)c1);
    bad += !cok;
    if (ol >= 0) yr_clip_set_text(old, (size_t)ol);
    printf("oscheck: pointer kind %d\n", yr_cursor_kind());
#ifdef _WIN32   /* (images and files on the clipboard: on the test machine only, they replace what is there) */
    static const uint8_t png4x3[] = { 0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a,0x00,0x00,0x00,0x0d,0x49,0x48,0x44,0x52,0x00,0x00,0x00,0x04,0x00,0x00,0x00,0x03,0x08,0x06,0x00,0x00,0x00,0xb4,0xf4,0xae,0xc6,0x00,0x00,0x00,0x29,0x49,0x44,0x41,0x54,0x78,0x9c,0x15,0xc8,0x31,0x01,0x00,0x30,0x0c,0xc3,0x30,0x03,0x1b,0x92,0x22,0x09,0xb0,0x80,0x18,0xab,0xd5,0x3b,0xf4,0x08,0xb8,0xef,0x28,0xaa,0x60,0x0c,0x45,0x9d,0x1f,0x35,0x14,0x55,0x0b,0xab,0x49,0x1d,0xc5,0xfe,0x38,0xa8,0xd8,0x00,0x00,0x00,0x00,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,0x82 };
    int64_t ci = yr_clip_set_image(png4x3, sizeof png4x3);
    uint8_t *pngback = NULL;
    size_t bl2 = yr_clip_image(&pngback);
    bool iok = ci != c1 && bl2 > 8 && !memcmp(pngback, "\x89PNG", 4);
    printf("oscheck: clipboard image round trip %s (%zu bytes back)\n", iok ? "ok" : "FAIL", bl2);
    free(pngback);
    bad += !iok;
    const char *fp[2] = { "C:\\Windows\\win.ini", "C:\\Windows\\system.ini" };
    yr_clip_set_files(fp, 2);
    char *got[YR_CLIP_FILES_MAX];
    int ng = yr_clip_files(got, YR_CLIP_FILES_MAX);
    bool fok = ng == 2 && !_stricmp(got[0], fp[0]) && !_stricmp(got[1], fp[1]);
    printf("oscheck: clipboard files round trip %s (%d back%s%s)\n", fok ? "ok" : "FAIL", ng, ng ? ": " : "", ng ? got[0] : "");
    for (int i = 0; i < ng; i++) free(got[i]);
    bad += !fok;
    if (ol >= 0) yr_clip_set_text(old, (size_t)ol);
#endif
    return bad ? 1 : 0;
}

/* yremote-lab audiocheck: a second of a quiet tone to the default output while capturing what it plays: the playback
 * and the loopback both work when the capture hears it (level > 0.01) */
static double ac_sum;
static long ac_n;
static uv_mutex_t ac_lock;
static void ac_fn(void *u, const float *pcm, int frames, uint64_t t) {
    (void)u; (void)t;
    uv_mutex_lock(&ac_lock);
    for (int i = 0; i < frames * 2; i++) ac_sum += (double)pcm[i] * pcm[i];
    ac_n += frames * 2;
    uv_mutex_unlock(&ac_lock);
}

static int lab_audiocheck(void) {
    uv_mutex_init(&ac_lock);
    char err[160] = "";
    yr_audio_out *o = yr_audio_play_open(err, sizeof err);
    printf("audiocheck: playback %s%s\n", o ? "open" : "FAILED: ", o ? "" : err);
    yr_audio_cap *c = yr_audio_capture_start(ac_fn, NULL, err, sizeof err);
    printf("audiocheck: capture %s%s\n", c ? "started" : "FAILED: ", c ? "" : err);
    static float pcm[480 * 2];
    uint64_t n = 0, t0 = yr_now_us();
    for (int k = 0; k < 100; k++) {   /* (1 s, 10 ms at a time, 0.1: quiet) */
        for (int i = 0; i < 480; i++, n++) pcm[i * 2] = pcm[i * 2 + 1] = (float)(0.1 * sin(2 * 3.14159265358979 * 440 * (double)n / 48000));
        if (o) yr_audio_play_write(o, pcm, 480);
        uint64_t due = t0 + n * 1000000u / 48000u, now = yr_now_us();
        if (due > now) yr_sleep_us(due - now);
    }
    yr_sleep_us(200000);
    yr_audio_capture_stop(c);
    yr_audio_play_close(o);
    double rms = ac_n ? sqrt(ac_sum / (double)ac_n) : 0;
    printf("audiocheck: captured %ld samples, level %.4f (played 0.0707) %s\n", ac_n, rms, o && c && rms > 0.01 ? "ok" : "FAIL");
    return o && c && rms > 0.01 ? 0 : 1;
}

static void usage(void) {
    fprintf(stderr, "usage: yremote-lab host|view|account|netem|bench|oscheck|keycheck [options] (see tools/lab/lab.c)\n");
    exit(2);
}

static unsigned allow_all(void *u, const yr_hello *h, const yr_caller *c) {
    (void)u; (void)h; (void)c;
    return YR_PERM_VIEW | YR_PERM_CONTROL | YR_PERM_CLIP | YR_PERM_FILE | YR_PERM_AUDIO;
}

int main(int argc, char **argv) {
    yr_ident_set(&yremote_ident);   /* (YRemote's: the lab runs its service and agent) */
    if (argc < 2) usage();
    char un[1100];   /* (a test machine whose screen is locked: said by the environment, or for what a service starts by a file) */
    yr_self_path(un, sizeof un - 16);
    size_t unl = strlen(un);
    strcat(un, ".unlocked");
    if (getenv("YREMOTE_LAB_UNLOCKED") || yr_exists(un)) yr_person_test_here();
    strcpy(un + unl, ".screen");   /* (the service's agent shows the real screen, not the synthetic one: its arguments are the service's) */
    bool scr = yr_exists(un);
    if (!strcmp(argv[1], "--user-host")) return yr_user_host_main(argc, argv);   /* (started by the host engine) */
    static char hostbuf[256];
    lab_opts o = { .mode = argv[1], .dir = "/tmp/yremote-lab", .host = "127.0.0.1", .port = 7200, .key = "yremote-lab",
                   .src = "synth", .w = 1920, .h = 1080, .fps = 60, .motion = 1, .fec = 1, .kbps = 8000, .quality = -1 };
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
#define ARG(name) (!strcmp(a, name) && v && (i++, 1))
        if (ARG("--port")) o.port = atoi(v);
        else if (ARG("--connect")) {
            yb_snprintf(hostbuf, sizeof hostbuf, "%s", v);
            char *colon = strrchr(hostbuf, ':');
            if (colon) { *colon = 0; o.port = atoi(colon + 1); }
            o.host = hostbuf;
        }
        else if (ARG("--key")) o.key = v;
        else if (ARG("--dir")) o.dir = v;
        else if (ARG("--login")) o.login = v;
        else if (!strcmp(a, "--host")) o.acct_host = true;
        else if (!strcmp(a, "--log-out")) o.acct_out = true;
        else if (ARG("--pipe")) o.pipe = v;
        else if (ARG("--via")) o.via = v;
        else if (ARG("--send")) o.send = v;
        else if (ARG("--wait")) o.wait = atoi(v);
        else if (ARG("--revoke")) o.revoke = v;
        else if (ARG("--bye")) o.bye = atof(v);
        else if (ARG("--send-again")) o.send_again = atof(v);
        else if (ARG("--area")) { if (sscanf(v, "%dx%d", &o.area_w, &o.area_h) != 2) usage(); }
        else if (ARG("--mode-at")) { o.mode_d = -1; if (sscanf(v, "%lf:%dx%d:%d", &o.mode_at, &o.mode_w, &o.mode_h, &o.mode_d) < 3) usage(); }
        else if (ARG("--display-at")) { o.display_at = atof(v); const char *c = strchr(v, ':'); o.display_to = c ? atoi(c + 1) : 1; }
        else if (ARG("--files-dir")) o.files_dir = v;
        else if (ARG("--tools")) o.tools = (unsigned)atoi(v);
        else if (ARG("--put")) o.put = v;
        else if (ARG("--get")) o.get = v;
        else if (ARG("--into")) o.into = v;
        else if (ARG("--fs-list")) o.fs_list = v;
        else if (ARG("--term")) o.term = v;
        else if (ARG("--fwd")) o.fwd = v;
        else if (ARG("--power")) o.power = v;
        else if (ARG("--record")) o.record = v;
        else if (ARG("--wake")) o.wake = v;
        else if (ARG("--answer")) o.answer = !strcmp(v, "over") ? YR_TA_OVER : !strcmp(v, "both") ? YR_TA_BOTH : YR_TA_SKIP;
        else if (!strcmp(a, "--no-pic")) o.no_pic = true;
        else if (!strcmp(a, "--fwd-lan")) o.fwd_lan = true;
        else if (!strcmp(a, "--privacy")) o.privacy = i + 1 < argc && argv[i + 1][0] != '-' ? argv[++i] : "";
        else if (!strcmp(a, "--console")) o.console = true;
        else if (ARG("--platform")) o.platform = v;
        else if (ARG("--number")) o.number = strtoull(v, NULL, 10);
        else if (ARG("--code")) o.code = v;
        else if (ARG("--password")) o.password = v;
        else if (ARG("--grant")) o.grant = v;
        else if (ARG("--ttl")) o.ttl = atoi(v);
        else if (ARG("--psk")) o.psk = v;
        else if (!strcmp(a, "--mark")) o.mark = true;
        else if (!strcmp(a, "--grant-only")) o.grant_only = true;
        else if (ARG("--src")) o.src = v;
        else if (ARG("--size")) { if (sscanf(v, "%dx%d", &o.w, &o.h) != 2) usage(); }
        else if (ARG("--fps")) o.fps = atoi(v);
        else if (ARG("--motion")) o.motion = atoi(v);
        else if (ARG("--fec")) o.fec = atoi(v);
        else if (ARG("--seconds")) o.seconds = atoi(v);
        else if (ARG("--codec")) o.codec = v;
        else if (ARG("--kbps")) o.kbps = atoi(v);
        else if (ARG("--min-qp")) o.min_qp = atoi(v);
        else if (ARG("--max-qp")) o.max_qp = atoi(v);
        else if (ARG("--frame-cap")) o.frame_cap = atoi(v);
        else if (ARG("--frames")) o.frames = atoi(v);
        else if (ARG("--listen")) o.listen = atoi(v);
        else if (ARG("--to")) o.to_port = atoi(v);
        else if (ARG("--to-ip")) o.to_ip = v;
        else if (ARG("--loss")) o.loss = atof(v);
        else if (ARG("--delay")) o.delay_ms = atof(v);
        else if (ARG("--jitter")) o.jitter_ms = atof(v);
        else if (ARG("--rate")) o.rate_mbit = atof(v);
        else if (ARG("--stall")) { if (sscanf(v, "%lf:%lf", &o.stall_every, &o.stall_max) != 2) usage(); }
        else if (ARG("--seed")) o.seed = atoi(v);
        else if (ARG("--quality")) o.quality = atoi(v);
        else if (ARG("--rate-steps")) { if (!lab_steps_parse(&o, v)) usage(); }
        else if (ARG("--src-fps")) o.src_fps = atoi(v);
        else if (ARG("--outage-at")) o.outage_at = atof(v);
        else if (ARG("--outage-for")) o.outage_for = atof(v);
        else if (!strcmp(a, "--relays-only")) o.relays_only = true;
        else if (!strcmp(a, "--same-clock")) o.same_clock = true;
        else if (!strcmp(a, "--lan")) o.lan = true;
        else if (!strcmp(a, "--input")) o.input = true;
        else if (!strcmp(a, "--moves")) o.moves = true;
        else if (!strcmp(a, "--wheel")) o.wheel = true;
        else if (!strcmp(a, "--inject")) o.inject = true;
        else if (ARG("--ask")) { sscanf(v, "%d,%d,%d,%d,%d", &o.ask_kbps, &o.ask_fps, &o.ask_444, &o.ask_mute, &o.ask_lock); }
        else if (ARG("--ask-at")) { sscanf(v, "%lf:%d", &o.ask_at, &o.ask_at_kbps); }
        else if (!strcmp(a, "--spawn")) o.spawn = true;
        else if (!strcmp(a, "--audio")) o.audio = true;
        else if (!strcmp(a, "--play")) o.play = true;
        else if (!strcmp(a, "--log-input")) o.log_input = true;
        else usage();
#undef ARG
    }
    if (!strcmp(o.mode, "host")) return lab_host(&o);
    if (!strcmp(o.mode, "view")) return lab_view(&o);
    if (!strcmp(o.mode, "netem")) return lab_netem(&o);
    if (!strcmp(o.mode, "bench")) return lab_bench(&o);
    if (!strcmp(o.mode, "account")) {
        yr_node_cfg nc;
        uint8_t psk[32];
        char *platform;
        size_t plen;
        node_common(&o, &nc, psk, &platform, &plen);
        return lab_account(&o, &nc);
    }
    if (!strcmp(o.mode, "desk")) {
        yr_node_cfg nc;
        uint8_t psk[32];
        char *platform;
        size_t plen;
        node_common(&o, &nc, psk, &platform, &plen);
        nc.psk = psk;
        return lab_desk(&o, &nc);
    }
    if (!strcmp(o.mode, "grants")) return lab_grants(&o);
    if (!strcmp(o.mode, "wake")) {   /* (this computer's networks; --wake MAC: the packet, for real) */
        yr_lan l[YR_LANS_MAX];
        uint8_t m[6];
        int n = yr_lans_here(l, YR_LANS_MAX);
        for (int i = 0; i < n; i++) printf("a %s card, its network %02x%02x%02x..\n", l[i].wired ? "wired" : "Wi-Fi", l[i].net[0], l[i].net[1], l[i].net[2]);
        if (!o.wake) return 0;
        return yr_mac_text(o.wake, m) ? -yr_wake_send(m) : 2;
    }
    if (!strcmp(o.mode, "oscheck")) return lab_oscheck();
    if (!strcmp(o.mode, "keycheck")) return lab_keycheck();
    if (!strcmp(o.mode, "audiocheck")) return lab_audiocheck();
    if (!strcmp(o.mode, "capcheck")) return lab_capcheck(&o);
    if (!strcmp(o.mode, "mute-on") || !strcmp(o.mode, "mute-off"))   /* (a test machine's output set: the checks' start) */
        return yr_audio_mute_set(!strcmp(o.mode, "mute-on")) ? 1 : 0;
    if (!strcmp(o.mode, "mute")) {   /* (yremote-lab mute: the default output's mute now, plans/11 T5's checks) */
        bool m = false;
        int r = yr_audio_mute_get(&m);
        printf("mute: %s\n", r ? "none on this output" : m ? "muted" : "on");
        return r ? 1 : 0;
    }
    if (!strcmp(o.mode, "setpw")) {   /* the access password of the host whose folder is --dir */
        if (!o.password || strlen(o.password) < 8) { fprintf(stderr, "lab setpw: --password of 8 characters or more\n"); return 2; }
        yr_mkdir(o.dir);
        return yr_conf_set_password(o.dir, o.password, strlen(o.password), NULL) ? 0 : 1;
    }
    if (!strcmp(o.mode, "svc-conf")) {   /* the service's settings as a window's one connection hears them, a line at each change */
        static const yr_node_hooks none;
        char up[1100], e2[200] = "", last[100] = "";
        yr_conf_ui_pipe(up, sizeof up);
        yr_node *n = yr_node_open(&(yr_node_cfg){ .pipe = up, .hooks = &none }, e2, sizeof e2);
        if (!n) { fprintf(stderr, "svc-conf: %s\n", e2); return 1; }
        for (uint64_t end = yr_now_us() + (uint64_t)o.seconds * 1000000u; yr_now_us() < end && !yr_node_lost(n); yr_sleep_us(20000)) {
            yr_access_conf ac;
            char t[YR_TOOLS_TEXT], line[100];
            if (!yr_node_pipe_conf(n, &ac)) continue;
            yr_tools_text(ac.tools, ac.fwd_lan, t);
            yb_snprintf(line, sizeof line, "tools [%s] owner_free %d", t, ac.owner_free);
            if (strcmp(line, last)) { puts(line); fflush(stdout); }
            strcpy(last, line);
        }
        if (yr_node_lost(n)) puts("lost");
        yr_node_close(n);
        return 0;
    }
    if (!strcmp(o.mode, "service")) {   /* the service (service.h) on a direct port, its pipe in --dir */
        yr_service_opts so = { .dir = o.dir, .spawn_agent = o.spawn, .console_session = o.console, .port = (uint16_t)o.port, .verbose = true };
        return yr_service_run(&so);
    }
    if (!strcmp(o.mode, "agent") || !strcmp(o.mode, "--agent")) {   /* (--agent: started by the service above) */
        if (getenv("YREMOTE_AUTO_ALLOW")) yr_agent_decide_by(allow_all);   /* (service-check.sh: no person to ask) */
        char pipe[1100];
        if (!o.pipe) { yr_conf_agent_pipe(o.dir, pipe, sizeof pipe); o.pipe = pipe; }
        yr_source *src = scr || (o.src && !strcmp(o.src, "screen")) ? NULL : lab_synth_source(o.w, o.h, o.motion);
        return yr_agent_run(o.dir, o.pipe, src);
    }
    usage();
    return 2;
}
