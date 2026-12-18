#include "ui/remote_view.h"
#include "os/wake.h"

#include <string.h>

void yr_remote_view_init(yr_remote_view *v) {
    memset(v, 0, sizeof *v);
    uv_mutex_init(&v->lock);
    v->fit = true;
}

void yr_remote_view_free(yr_remote_view *v, cui_ctx *ui) {
    uv_mutex_lock(&v->lock);
    yr_vdec_release(&v->pic);
    uv_mutex_unlock(&v->lock);
    if (ui)
        for (int i = 0; i < 3; i++) if (v->tex[i]) cui_image_destroy(ui, v->tex[i]);
    uv_mutex_destroy(&v->lock);
}

void yr_remote_view_put(yr_remote_view *v, yr_vpic *pic, const yr_pic_meta *m) {
    uv_mutex_lock(&v->lock);
    if (v->pic.image) { yr_vdec_release(&v->pic); v->replaced++; }
    v->pic = *pic;
    v->meta = *m;
    pic->image = NULL;
    uv_mutex_unlock(&v->lock);
    yr_wake_ui();
}

static void take(cui_ctx *ui, yr_remote_view *v) {
    uv_mutex_lock(&v->lock);
    yr_vpic pic = v->pic;
    yr_pic_meta m = v->meta;
    v->pic.image = NULL;
    uv_mutex_unlock(&v->lock);
    if (!pic.image) return;
    int w = 0, h = 0;
    cui_texture t = cui_image_wrap(ui, pic.image, &w, &h);
    yr_vdec_release(&pic);   /* (the texture keeps the image) */
    if (!t) return;
    v->ti = (v->ti + 1) % 3;
    if (v->tex[v->ti]) cui_image_destroy(ui, v->tex[v->ti]);   /* (two newer ones shown since) */
    v->tex[v->ti] = t;
    v->w = w;
    v->h = h;
    v->shown++;
    v->last_total_ms = m.t_decoded > m.t_capture_host ? (double)(m.t_decoded - m.t_capture_host) / 1000.0 : 0;
}

void yr_remote_view_build(cui_ctx *ui, yr_remote_view *v, float width, float height) {
    take(ui, v);
    cui_texture t = v->tex[v->ti];
    if (!t || !v->w || !v->h) {
        cui_skeleton(ui, CUI_PX(width), height);   /* (no picture yet: a placeholder, never a blank frame) */
        return;
    }
    /* the picture's points: pixels over the window's scale, fitted (aspect kept) or 1:1 */
    float s = cui_dpi_scale(ui) > 0 ? cui_dpi_scale(ui) : 1;
    float iw = (float)v->w / s, ih = (float)v->h / s;
    if (v->fit && (iw > width || ih > height)) {
        float k = width / iw < height / ih ? width / iw : height / ih;
        iw *= k;
        ih *= k;
    }
    cui_box(ui, .width = CUI_PX(width), .height = CUI_PX(height), .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
        cui_image(ui, t, .width = CUI_PX(iw), .height = CUI_PX(ih));
    }
}
