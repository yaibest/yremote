/* The viewer engine: connects to a host, says hello, receives the video, decides what to decode (proto/policy.h's
 * viewer side), decodes on its own thread, acknowledges LTRs and frames, tells losses, and sends input. No CUI here:
 * the picture goes to a callback (the app's mailbox, or the lab's counters).
 *
 * Threads: libnpf's (the hooks: frames are parsed and queued), the decoder's (decode, acks, the picture callback),
 * and the caller's (input, view). The queue to the decoder is bounded (YR_DECODE_QUEUE): full, the oldest goes and a
 * loss is told. */
#ifndef YR_VIEWER_H
#define YR_VIEWER_H

#include "os/video.h"
#include "proto/caps.h"
#include "proto/input.h"
#include "session/node.h"

#include <stdbool.h>
#include <stdint.h>

#define YR_DECODE_QUEUE 16

enum { YR_VS_CONNECTING = 0, YR_VS_ASKING, YR_VS_LIVE, YR_VS_REFUSED, YR_VS_CLOSED };

typedef struct {
    uint32_t frame;
    uint64_t t_capture_host, t_encoded_host;   /* the host's clock */
    uint64_t t_recv, t_decoded;                /* this side's clock */
    uint32_t input_seq;
} yr_pic_meta;

typedef struct {
    void (*state)(void *u, int state, const char *why);
    void (*welcome)(void *u, const yr_welcome *w);
    /* a decoded picture: the callee owns pic (yr_vdec_release it) */
    void (*picture)(void *u, yr_vpic *pic, const yr_pic_meta *m);
    void *u;
} yr_viewer_hooks;

typedef struct {
    yr_node_cfg node;                /* (hooks and u are the engine's) */
    /* the host: direct (host, port, psk) or by number on the platform (number, password: once, to pair) */
    const char *direct_host;
    uint16_t direct_port;
    const uint8_t *psk;
    uint64_t number;
    const char *password;
    const char *name;                /* this device's name, in the host's prompt */
    unsigned want;                   /* YR_PERM_* */
    uint16_t screen_w, screen_h;
    float scale;
    yr_viewer_hooks hooks;
} yr_viewer_cfg;

typedef struct yr_viewer yr_viewer;

yr_viewer *yr_viewer_open(const yr_viewer_cfg *c, char *err, size_t errcap);
void yr_viewer_close(yr_viewer *v);
int yr_viewer_state(yr_viewer *v);
/* input (any thread): seq and ms are filled in here */
void yr_viewer_input(yr_viewer *v, yr_input *e);
void yr_viewer_view(yr_viewer *v, const yr_view *view);

typedef struct {
    int state, path, rtt_ms;
    uint64_t frames_in, bytes_in, decoded, decode_failed, skipped, losses_told, queue_dropped, ltr_acks;
    double decode_p50;               /* received -> decoded, ms */
} yr_viewer_stats;
void yr_viewer_stats_get(yr_viewer *v, yr_viewer_stats *s);

#endif
