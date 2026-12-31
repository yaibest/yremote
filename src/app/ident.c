/* YRemote as the libraries name it: ybase's YB_APP (base/app.h: what ybase puts in paths, variables and messages) and
 * libyremote's identity (yremote/base/ident.h: the service's name, folders, pipes, launchd's labels). Both are the
 * program's, never the library's; main (and the lab's) sets the identity first thing. */
#include "base/app.h"
#include "ident.h"     /* (beside it: the phones' build has no src/ to look in) */

#include <stddef.h>

const yb_app_info YB_APP = { "yremote", "YRemote", "YREMOTE_", ".yremote", "best.yai.yremote", "0.0.0" };

const yr_ident yremote_ident = { "yremote", "YRemote", "best.yai.yremote", NULL, 1 };
