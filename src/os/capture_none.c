/* Systems without screen capture yet. */
#include "os/capture.h"
#include "base/util.h"

int yr_capture_displays(yr_capture_display *out, int max) { (void)out; (void)max; return 0; }
yr_capture *yr_capture_start(int index, uint16_t max_h, uint16_t fps, yr_capture_fn fn, void *u, uint16_t *w, uint16_t *h,
                             char *err, size_t errcap) {
    (void)index; (void)max_h; (void)fps; (void)fn; (void)u; (void)w; (void)h;
    yr_snprintf(err, errcap, "no screen capture on this system yet");
    return NULL;
}
void yr_capture_stop(yr_capture *c) { (void)c; }
bool yr_capture_allowed(bool ask) { (void)ask; return true; }
