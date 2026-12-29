/* Takes for the website and the film (site/README.md): YREMOTE_TAKE=<path> writes the window's frames as raw RGBA to that
 * path (a FIFO site/tools/take.sh reads with ffmpeg), the pointer drawn in. Off unless that variable is set. The window is
 * never on the screen then (nor for YREMOTE_TAKE_STILLS): no Dock icon, no focus taken, the person's mouse and keys not in it. */
#ifndef YREMOTE_TAKE_H
#define YREMOTE_TAKE_H
#include "cui/cui.h"
#include "cui/cui_app.h"

bool take_unseen(void);                           /* the window is to stay off the screen: a take or its stills are made */
float take_dt(void);                              /* the window's fixed step (1 / YREMOTE_TAKE_FPS, 60); 0: no take */
void take_set(bool on);                           /* frames written, or held back while a scene gets ready */
void take_frame(cui_ctx *ui, cui_app *app);       /* after the window's frame was built */
void take_pointer(bool shown);                    /* the window's pointer: put away over a remote picture, which has its own */
void take_still(const char *name);                /* this frame into <YREMOTE_TAKE_STILLS>/<name>.png, no pointer */
void take_end(void);
#endif
