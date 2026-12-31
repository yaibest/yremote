/* yremote-lab: the experiments of batch 1 over the real engines (docs/plans/01-foundation.md, docs/lab.md). */
#ifndef YR_LAB_H
#define YR_LAB_H

#include "yremote/session/node.h"

#include "yremote/host/host.h"
#include "yremote/os/time.h"
#include "yremote/os/video.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const char *mode;
    const char *dir;                 /* libnpf's data directory */
    const char *login;               /* account: name:password; NULL: the browser's login begun and given up */
    bool acct_host, acct_out;        /* account: on this computer's host node; logged out again */
    const char *platform;            /* a platform config file: the platform instead of direct */
    const char *host;                /* view: direct host */
    int port;                        /* host: listen; view: connect */
    const char *key;                 /* direct: the pre-shared key's passphrase */
    uint64_t number;                 /* view: the host's number on the platform */
    const char *code;                /* view: a share code (pairing), once */
    const char *password;            /* the access password (host: required; view: given) */
    const char *grant;               /* host: one-time grants' tokens (hex, comma separated); view: the one to give */
    bool grant_only;
    const char *psk;                 /* direct: the key itself (64 hex), over --key's passphrase */                 /* host: only grants let a viewer in */
    const char *src;                 /* host: synth | screen | a film (play.c) */
    int w, h, fps, motion, seconds, fec;
    bool relays_only, same_clock, input, log_input;
    bool lan;                        /* netem: a viewer on another machine too (else this one's only) */
    const char *to_ip;               /* netem: a host on another machine (NULL: this one) */
    bool moves;                      /* view: moves every 20 ms and a click every 0.5 s (plans/09 S2) */
    bool wheel;                      /* view: a wheel notch every 0.5 s, the scroll hint checked (plans/10 X1) */
    bool inject;                     /* host: the viewers' input into this computer (a test machine) */
    int quality;                     /* view: --quality 0|1|2 (YR_Q_*), told with the area; -1: not */
    int ask_kbps, ask_fps, ask_444, ask_mute, ask_lock;   /* view: the control center's asks at live (plans/11 T4, T5) */
    double ask_at;                   /* view: at this second another rate at most */
    int ask_at_kbps;
    const char *pipe;                /* agent: the service's pipe */
    const char *via;                 /* view: through this service's pipe for windows (its libnpf instance) */
    const char *send, *files_dir;    /* view: a file to send; where received files go (NULL: downloads) */
    double display_at;
    int area_w, area_h;           /* view: the picture area told to the host once live (--area WxH; 0 none) */               /* view: at this second after live, show display display_to (0: never) */
    int display_to;
    double mode_at;                  /* view: --mode-at T:WxH[:D]: at T s after live display D (the one shown) to that resolution (0x0: its own) */
    int mode_w, mode_h, mode_d;
    bool audio, play;                /* host: the tone as sound; view: want sound, and play it */
    double outage_at, outage_for;    /* netem: seconds after its first packet, nothing passes for outage_for seconds */
    bool spawn;                      /* service: start the agent itself */
    /* bench */
    const char *codec;
    int kbps, min_qp, max_qp, frame_cap, frames;
    /* netem */
    int listen, to_port;
    double loss, delay_ms, jitter_ms, rate_mbit;
    double stall_every, stall_max;   /* --stall E:M: about every E ms the path stands still for up to M ms, then lets go of all of it (a radio's) */
    int seed;                        /* --seed N: other losses and stalls (0: the same ones every run) */
    /* --rate-steps T:R,T:R...: from T s after netem starts (or the viewer is live) the bottleneck is R Mbit/s (0: none);
     * the viewer takes the same steps to measure each phase (plans/09 M1) */
#define LAB_STEPS_MAX 8
    int nsteps;
    double step_at[LAB_STEPS_MAX], step_rate[LAB_STEPS_MAX];
    int src_fps;                     /* view: the source's frame rate (default 60), for the frames that never came */
    int wait;                       /* view: gives up when not live after this many seconds (0: 60) */
    bool mark;                       /* host: the mark on this screen while a viewer is here */
    double bye;                      /* host: at this many seconds every viewer is disconnected, as its person would (0: not) */
    const char *revoke;              /* host: T:MASK[,T:MASK...]: at T s these permissions (YR_PERM_*) taken back from every viewer */
    unsigned tools;                  /* host: the remote tools open to who gives the password (YR_PERM_*) */
    bool no_pic;                     /* view: the tools only, no picture */
    bool console;                    /* service: as the installed one (run as SYSTEM, its session process in the console's session) */
    const char *term;                 /* --term: terms.c */
    const char *fwd;                  /* view: --fwd LOCAL:HOST:PORT[,...]: those ports forwarded (YR_PERM_FWD) */
    bool fwd_lan;                    /* host: --fwd-lan: the forwarded ports may go to the local network too */
    const char *privacy;             /* host: --privacy fake|system[,stuck=S]; view: --privacy (privacy.c) */
    const char *power;               /* host: --power fake; view: --power restart|shutdown|logout[,back=S] (keep.c) */
    const char *wake;                /* view: --wake MAC (keep.c); mode wake: --wake MAC sent from here */
    const char *record;              /* view: --record DIR (keep.c) */
    const char *put, *get, *into, *fs_list;   /* view: tasks.c */
    int answer;                      /* view: YR_TA_* for what is there already (0: the task stays asking) */
    int ttl;                         /* desk: a grant's life in seconds (0: as it is) */
    double send_again;              /* view: --send once more this many seconds in */
} lab_opts;

/* the steps' rate at t seconds (rate_mbit before the first) */
double lab_rate_at(const lab_opts *o, double t);
bool lab_steps_parse(lab_opts *o, const char *v);

/* a run's pictures and bytes in, for lab_measures (measure.c) */
typedef struct {
    int n, from;                     /* pictures, and the first one after the warm-up */
    const uint32_t *frame;           /* the host's frame numbers */
    const uint64_t *t_dec;           /* decoded, this side's clock (us) */
    const float *total;              /* capture -> decoded, ms (0: not the same clock) */
    int nb;                          /* bytes-in samples */
    const uint64_t *b_t, *b_bytes;
    uint64_t t0;                     /* the viewer's start (the steps' zero, less steps_offset_s) */
    double steps_offset_s;           /* how long netem ran before the viewer started */
} lab_meas;
void lab_measures(const lab_opts *o, const lab_meas *m);

/* the view's files and folders (tasks.c) */
struct yr_viewer;
const void *lab_privacy(const char *how, const char *dir);   /* (the host's yr_privacy_ops) */
void lab_privacy_tick(struct yr_viewer *v);
const void *lab_power(const char *dir);   /* (the host's yr_power_ops) */
void lab_keep_tick(struct yr_viewer *v, const lab_opts *o, uint64_t live);
void lab_keep_end(struct yr_viewer *v, const lab_opts *o);
bool lab_tasks_wanted(const lab_opts *o);
bool lab_tasks_tick(struct yr_viewer *v, const lab_opts *o);
int lab_host(const lab_opts *o);
int lab_view(const lab_opts *o);
int lab_netem(const lab_opts *o);
int lab_bench(const lab_opts *o);
int lab_account(const lab_opts *o, const yr_node_cfg *nc);   /* account.c */
int lab_desk(const lab_opts *o, const yr_node_cfg *nc);      /* grants.c: a host as a program that makes grants runs it */
int lab_grants(const lab_opts *o);                           /* grants.c: the grants, checked through the phones' calls */
int lab_capcheck(const lab_opts *o);   /* capcheck.c */

/* new pages: the source's motion 5 and what the viewer sees of it (pages.c) */
#define LAB_PAGE_US 2000000u
void lab_page_paint(uint8_t *px, int w, int h, uint32_t page);   /* page: the monotonic clock / LAB_PAGE_US */
void lab_pages_start(int w, int h);
bool lab_pages_picture(const yr_vpic *pic, uint64_t captured, uint64_t decoded);   /* true: it releases it */
void lab_pages_end(void);
yr_audio_source *lab_tone_source(void);
yr_source *lab_synth_source(int w, int h, int motion);
yr_source *lab_play_source(const char *file, int w, int h);   /* play.c: a film as the screen */

#endif
