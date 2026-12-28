#include "app/strings.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/desk.h"

#include <stdlib.h>

void strings_init(void) {
    char loc[32] = "";
    if (getenv("YREMOTE_LANG")) yb_snprintf(loc, sizeof loc, "%s", getenv("YREMOTE_LANG"));   /* (takes and tests) */
    else yr_locale(loc, sizeof loc);
    kit_tr_set_locale(loc[0] ? loc : "en-US");   /* (each catalog takes its closest table: zh-TW gets zh-CN) */
    /* the tables chosen now, on the main thread before any other starts: after this S() only reads (the platform's
     * worker uses it too), as long as the language stays (it is set only here) */
    (void)kit_tr(&kit_tr_yremote, 0);
}
