/* The picture onto a Surface: the decoder's hardware buffer as a texture (no copy), one quad where the engine says, on a
 * thread of its own (the interface's never waits for the screen). The newest picture wins; the rest are never drawn. */
#ifndef PAINTER_H
#define PAINTER_H

#include <android/native_window.h>
#include <stdbool.h>

#include "yremote/viewer/viewer.h"

typedef struct painter painter;
painter *painter_new(void);
void painter_free(painter *p);
/* NULL: the surface goes; it is not touched any more when this returns */
void painter_surface(painter *p, ANativeWindow *w);
/* a new picture (NULL: the same one; its from now on) and where: x, y, w, h in pixels of the surface */
void painter_show(painter *p, yr_vpic *pic, const yr_pic_meta *m, const float at[4]);
/* the middle of the last ones, ms: decoded -> on the glass, an input -> its picture on the glass; 0 none measured */
void painter_figures(painter *p, double *show, double *input);

#endif
