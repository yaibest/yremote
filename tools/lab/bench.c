/* yremote-lab bench: the encoder alone, for E2 (H.264 vs HEVC), E4 (a QP cap), E6 (a frame cap). Encodes N frames of the
 * synthetic desktop at a rate, decodes them, and compares each with its source: PSNR of the luma (BT.601 weights) over
 * the whole picture, the frame sizes, the encode time.
 *   yremote-lab bench [--codec h264|hevc] [--kbps 8000] [--min-qp 0] [--max-qp 0] [--frame-cap 0] [--size 1920x1080]
 *                     [--frames 300] [--motion 1]
 * YREMOTE_LAB_IMAGE's page (synth.c) in place of the drawing: text and photos, what a rate is really short for. --motion 5:
 * new pages (pages.c), still in between: the size of each and how good it is, by the finest QP allowed (policy.c PAGE). */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/video.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>

void lab_paint(uint8_t *px, int w, int h, int stride, uint32_t seq, int motion);   /* synth.c */

#define PAGE_EVERY 20           /* --motion 5: a new page every so many pictures ... */
#define PAGE_STEP_US 50000u     /* ... one this often, as the host hands a still one out again */

typedef struct {
    uint8_t *data;
    size_t len;
    uint8_t params[1024];
    size_t params_len;
    bool key;
    int n;                      /* which source it is of: an encoder short of rate gives frames up */
    uint64_t t_capture, t_out;
} bframe;

static bframe *bf;
static int nbf, maxbf;

static void got(void *u, const yr_venc_out *o) {
    (void)u;
    if (nbf >= maxbf) return;
    bframe *f = &bf[nbf++];
    f->data = yb_malloc(o->len);
    memcpy(f->data, o->data, o->len);
    f->len = o->len;
    f->params_len = o->params_len <= sizeof f->params ? o->params_len : 0;
    if (f->params_len) memcpy(f->params, o->params, f->params_len);
    f->key = o->key;
    f->n = (int)o->input_seq - 1;
    f->t_capture = o->t_capture;
    f->t_out = yr_now_us();
}

static double psnr_luma(const uint8_t *bgra_src, const uint8_t *rgba_dec, int w, int h) {
    double se = 0;
    size_t n = (size_t)w * h;
    for (size_t i = 0; i < n; i++) {
        const uint8_t *a = bgra_src + i * 4, *b = rgba_dec + i * 4;
        double ya = 0.299 * a[2] + 0.587 * a[1] + 0.114 * a[0];
        double yb = 0.299 * b[0] + 0.587 * b[1] + 0.114 * b[2];
        se += (ya - yb) * (ya - yb);
    }
    double mse = se / (double)n;
    return mse <= 1e-9 ? 99 : 10 * log10(255.0 * 255.0 / mse);
}

int lab_bench(const lab_opts *o) {
    int w = o->w, h = o->h, frames = o->frames ? o->frames : 300;
    maxbf = frames + 8;
    bf = yb_calloc((size_t)maxbf, sizeof *bf);
    uint8_t codec = o->codec && !strcmp(o->codec, "h264") ? YR_CODEC_H264 : YR_CODEC_HEVC;
    yr_venc_cfg c = { codec, YR_CHROMA_420, (uint16_t)w, (uint16_t)h, (uint16_t)o->fps, (uint32_t)o->kbps,
                      (uint32_t)o->frame_cap, o->max_qp, true, 0 };
    char err[160];
    yr_venc *e = yr_venc_open(&c, got, NULL, err, sizeof err);
    if (!e) { fprintf(stderr, "bench: %s\n", err); return 2; }
    if (o->min_qp > 0 && !yr_venc_min_qp(e, o->min_qp)) { fprintf(stderr, "bench: this encoder takes no --min-qp\n"); return 2; }
    /* the sources kept (to compare after decoding): every 10th, or each page, to bound memory */
    bool pages = o->motion == 5;
    int keep_every = pages ? PAGE_EVERY : 10;
    uint8_t **src = yb_calloc((size_t)frames / (size_t)keep_every + 1, sizeof *src);
    uint8_t *px = yb_malloc((size_t)w * h * 4);
    void *img = NULL;
    uint64_t born = yr_now_us();
    for (int i = 0; i < frames; i++) {
        if (!pages) lab_paint(px, w, h, w * 4, (uint32_t)i, o->motion);
        else {
            uint64_t due = born + (uint64_t)i * PAGE_STEP_US, now = yr_now_us();
            if (now < due) uv_sleep((unsigned)((due - now) / 1000u));
            if (i % PAGE_EVERY == 0) lab_page_paint(px, w, h, (uint32_t)(i / PAGE_EVERY));
        }
        if (!img) img = yr_image_from_bgra(px, w, h, w * 4);
        else yr_image_write(img, px, w * 4);
        if (i % keep_every == 0) { src[i / keep_every] = yb_malloc((size_t)w * h * 4); memcpy(src[i / keep_every], px, (size_t)w * h * 4); }
        yr_venc_encode(e, img, yr_now_us(), (uint32_t)i + 1, i == 0 ? YR_ENC_KEY : YR_ENC_NORMAL);
        yr_venc_flush(e);   /* (one at a time: the encode time is the frame's own) */
    }
    yr_image_release(img);
    yr_venc_close(e);
    yr_vdec *d = yr_vdec_open(err, sizeof err);
    uint8_t *rgba = yb_malloc((size_t)w * h * 4);
    double psum = 0, pmin = 99, enc_sum = 0;
    int pn = 0, dfail = 0;
    size_t bytes = 0, maxf = 0, keyb = 0;
    struct { size_t own, more; double db; } *page = yb_calloc((size_t)frames / (size_t)keep_every + 1, sizeof *page);
    for (int i = 0; i < nbf; i++) {
        bframe *f = &bf[i];
        bytes += f->len;
        if (f->n % keep_every == 0) page[f->n / keep_every].own = f->len; else page[f->n / keep_every].more += f->len;
        if (f->key) keyb = f->len; else if (f->len > maxf) maxf = f->len;
        enc_sum += (double)(f->t_out - f->t_capture) / 1000.0;
        yr_vpic pic;
        int r = yr_vdec_decode(d, codec, YR_CHROMA_420, f->params, f->params_len, f->data, f->len, &pic);
        if (r != 0) { dfail++; continue; }
        int n = f->n;   /* (its own source: compared by its place among the outputs, every frame after one given up read 21 dB,
                         * and E4 took that for a cliff of the encoder's: 2026-12-23) */
        if (n >= 0 && n < frames && n % keep_every == 0 && src[n / keep_every] && pic.w == w && pic.h == h &&
            yr_vpic_rgba(&pic, rgba, (size_t)w * h * 4)) {
            double p = psnr_luma(src[n / keep_every], rgba, w, h);
            page[n / keep_every].db = p;
            psum += p;
            pn++;
            if (p < pmin) pmin = p;
        }
        yr_vdec_release(&pic);
    }
    double secs = pages ? (double)frames * PAGE_STEP_US / 1e6 : (double)frames / (o->fps ? o->fps : 60);
    printf("bench %s %dx%d @%d %d kbps min-qp %d max-qp %d frame-cap %d motion %d: %d of %d frames, %.2f Mbit/s real, key %zu B, largest P "
           "%zu B, PSNR(Y) avg %.2f min %.2f dB, encode avg %.2f ms, decode failures %d\n",
           codec == YR_CODEC_H264 ? "H.264" : "HEVC", w, h, o->fps, o->kbps, o->min_qp, o->max_qp, o->frame_cap, o->motion, nbf, frames,
           (double)bytes * 8 / secs / 1e6, keyb, maxf, pn ? psum / pn : 0, pmin, nbf ? enc_sum / nbf : 0, dfail);
    for (int p = 0; pages && p * PAGE_EVERY < frames; p++)
        printf("  page %d, %-5s %4zu KB at %.1f dB, %zu KB more until the next\n", p, p % 3 == 2 ? "photo" : "text", page[p].own / 1000, page[p].db,
               page[p].more / 1000);
    yr_vdec_close(d);
    return 0;
}
