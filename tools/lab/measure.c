/* The viewer's measures of a run (docs/plans/09-smooth.md M2): from each decoded picture's host frame number, its
 * decode time and its capture -> decoded (same clock), and the bytes in every so often. Printed in one block of fixed
 * lines ("=== measures"), so a run's numbers go straight into docs/lab.md:
 *   delivered   pictures a second, the frames the source painted that never came (against --src-fps), the frame
 *               numbers missing (sent by the host, not decoded here)
 *   interval    between two decoded pictures: p50 / p99 / max
 *   freezes     intervals over 200 ms: how many, how long in all
 *   phase       with --rate-steps: each phase's Mbit/s in, capture -> decoded p50 / p95, and how long after the step the
 *               bytes in came to 90 % of that phase's best second (the recovery)
 * The decode time stands for the present: the lab has no screen. */
#include "lab.h"
#include "yremote/base/yrutil.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FREEZE_MS 200.0

static int cmpd(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static double pct(double *s, int n, double p) { return n ? s[(int)((n - 1) * p + 0.5)] : 0; }

void lab_measures(const lab_opts *o, const lab_meas *m) {
    int from = m->from, n = m->n - m->from;
    printf("=== measures ===\n");
    if (n < 2) { printf("  (fewer than two pictures)\n"); return; }
    double secs = (double)(m->t_dec[m->n - 1] - m->t_dec[from]) / 1e6;
    int src_fps = o->src_fps > 0 ? o->src_fps : 60;
    double fps = secs > 0 ? (n - 1) / secs : 0;
    double never = src_fps * secs > 0 ? 100.0 * (1.0 - (n - 1) / (src_fps * secs)) : 0;
    if (never < 0) never = 0;
    uint64_t missing = 0;
    for (int i = from + 1; i < m->n; i++)
        if (m->frame[i] > m->frame[i - 1] + 1) missing += m->frame[i] - m->frame[i - 1] - 1;
    printf("  delivered   %.1f fps over %.1f s; %.1f %% of the source's %d fps never shown; %llu frame numbers missing\n", fps,
           secs, never, src_fps, (unsigned long long)missing);
    double *iv = yb_malloc(sizeof(double) * (size_t)n);
    int k = 0, freezes = 0;
    double frozen = 0;
    for (int i = from + 1; i < m->n; i++) {
        double d = (double)(m->t_dec[i] - m->t_dec[i - 1]) / 1000.0;
        iv[k++] = d;
        if (d > FREEZE_MS) { freezes++; frozen += d; }
    }
    qsort(iv, (size_t)k, sizeof iv[0], cmpd);
    printf("  interval    p50 %.1f  p99 %.1f  max %.1f ms\n", pct(iv, k, 0.5), pct(iv, k, 0.99), iv[k - 1]);
    printf("  freezes     %d over %.0f ms, %.2f s in all\n", freezes, FREEZE_MS, frozen / 1000.0);
    free(iv);
    if (!o->nsteps || !m->nb) return;
    /* the phases: before the first step, then each step's; t from the viewer's start plus the netem's head start */
    double off = m->steps_offset_s;
    for (int p = -1; p < o->nsteps; p++) {
        double a = p < 0 ? 0 : o->step_at[p] - off, b = p + 1 < o->nsteps ? o->step_at[p + 1] - off : 1e9;
        double rate = p < 0 ? o->rate_mbit : o->step_rate[p];
        if (p < 0 && o->step_at[0] <= 0) continue;   /* (the first step at once: no phase before it) */
        /* bytes in: one-second windows inside the phase */
        double best = 0, sum_b = 0, sum_t = 0;
        double win[512];
        double wt[512];
        int nw = 0;
        for (int i = 1; i < m->nb; i++) {
            double t = (double)(m->b_t[i] - m->t0) / 1e6;
            if (t < a || t > b) continue;
            double dt = (double)(m->b_t[i] - m->b_t[i - 1]) / 1e6;
            sum_b += (double)(m->b_bytes[i] - m->b_bytes[i - 1]);
            sum_t += dt;
            /* the second ending here */
            int j = i;
            while (j > 0 && m->b_t[i] - m->b_t[j - 1] <= 1000000u) j--;
            double span = (double)(m->b_t[i] - m->b_t[j]) / 1e6;
            if (span >= 0.9 && (double)(m->b_t[j] - m->t0) / 1e6 >= a && nw < 512) {
                win[nw] = (double)(m->b_bytes[i] - m->b_bytes[j]) * 8 / span / 1e6;
                wt[nw++] = t;
                if (win[nw - 1] > best) best = win[nw - 1];
            }
        }
        double recover = -1;
        for (int w = 0; w < nw; w++)
            if (win[w] >= 0.9 * best) { recover = wt[w] - a; break; }
        /* capture -> decoded inside the phase */
        double *lat = yb_malloc(sizeof(double) * (size_t)m->n);
        int nl = 0;
        for (int i = from; i < m->n; i++) {
            double t = (double)(m->t_dec[i] - m->t0) / 1e6;
            if (t >= a && t < b && m->total[i] > 0) lat[nl++] = m->total[i];
        }
        qsort(lat, (size_t)nl, sizeof lat[0], cmpd);
        char rs[32], rv[32];
        if (rate > 0) yb_snprintf(rs, sizeof rs, "%.1f Mbit/s", rate);
        else yb_snprintf(rs, sizeof rs, "no limit");
        if (recover >= 0) yb_snprintf(rv, sizeof rv, "%.2f s", recover);
        else yb_snprintf(rv, sizeof rv, "-");
        printf("  phase %5.1f s %-12s in %6.2f Mbit/s (best second %6.2f, 90 %% of it after %s), captured->decoded "
               "p50 %.1f p95 %.1f ms (n=%d)\n",
               p < 0 ? 0 : o->step_at[p], rs, sum_t > 0 ? sum_b * 8 / sum_t / 1e6 : 0, best, rv, nl ? pct(lat, nl, 0.5) : 0,
               nl ? pct(lat, nl, 0.95) : 0, nl);
        free(lat);
    }
}
