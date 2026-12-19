/* yremote-lab: the experiments of batch 1 over the real engines (docs/plans/01-foundation.md, docs/lab.md). */
#ifndef YR_LAB_H
#define YR_LAB_H

#include "host/host.h"
#include "os/time.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const char *mode;
    const char *dir;                 /* libnpf's data directory */
    const char *platform;            /* a platform config file: the platform instead of direct */
    const char *host;                /* view: direct host */
    int port;                        /* host: listen; view: connect */
    const char *key;                 /* direct: the pre-shared key's passphrase */
    uint64_t number;                 /* view: the host's number on the platform */
    const char *code;                /* view: a share code (pairing), once */
    const char *password;            /* the access password (host: required; view: given) */
    const char *src;                 /* host: synth | screen */
    int w, h, fps, motion, seconds, fec;
    bool relays_only, same_clock, input, log_input;
    const char *pipe;                /* agent: the service's pipe */
    const char *via;                 /* view: through this service's pipe for windows (its libnpf instance) */
    const char *send, *files_dir;    /* view: a file to send; where received files go (NULL: downloads) */
    double display_at;
    int area_w, area_h;           /* view: the picture area told to the host once live (--area WxH; 0 none) */               /* view: at this second after live, show display display_to (0: never) */
    int display_to;
    bool audio, play;                /* host: the tone as sound; view: want sound, and play it */
    double outage_at, outage_for;    /* netem: seconds after its start, nothing passes for outage_for seconds */
    bool spawn;                      /* service: start the agent itself */
    /* bench */
    const char *codec;
    int kbps, max_qp, frame_cap, frames;
    /* netem */
    int listen, to_port;
    double loss, delay_ms, jitter_ms, rate_mbit;
} lab_opts;

int lab_host(const lab_opts *o);
int lab_view(const lab_opts *o);
int lab_netem(const lab_opts *o);
int lab_bench(const lab_opts *o);
yr_audio_source *lab_tone_source(void);
yr_source *lab_synth_source(int w, int h, int motion);

#endif
