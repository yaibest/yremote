// The engine's numbers, as its headers have them (libyremote proto/caps.h, fs.h, files.h, session/tasks.h, viewer/touch.h,
// termc.h, account.h, book.h, os/tree.h).
package best.yai.yremote.engine

object Yr {
    const val PERM_CONTROL = 2
    const val OS_MAC = 1; const val OS_WINDOWS = 2; const val OS_LINUX = 3          // (0: not said)
    const val TOUCH_PAD = 0; const val TOUCH_DIRECT = 1
    const val TP_DOWN = 0; const val TP_MOVE = 1; const val TP_UP = 2; const val TP_CANCEL = 3
    const val TS_KEYS = 3
    const val CK_ARROW = 1
    const val BTN_LEFT = 1; const val BTN_RIGHT = 2; const val BTN_MIDDLE = 3; const val BTN_BACK = 4; const val BTN_FORWARD = 5
    const val SPEED_MIN = 0.4f; const val SPEED_MAX = 3f        // (YR_TOUCH_SPEED_*)
    const val KM_PHYSICAL = 0; const val KM_AUTO = 1; const val KM_CTRL_CMD = 2; const val KM_ALT_CMD = 3
    const val PD_WINDOWS = 0; const val PD_DESKTOP = 1
    const val KP_MAIN = 0; const val KP_MORE = 1; const val KP_WIDE = 2; const val KP_FULL = 3; const val KP_ROWS = 6; const val KP_GAP = 0; const val KP_FLIP = 1
    const val Q_SMOOTH = 0; const val Q_SHARP = 1; const val Q_ORIGINAL = 2
    const val ON_YES = 1; const val ON_NO = 2
    const val TARGET_BAD = 0; const val TARGET_NUMBER = 1

    const val PFE_ADDRESS = 1; const val PFE_NO_MODEL = 3; const val PFE_HTTP = 4; const val PFE_NET = 5; const val BPE_ID = 20

    const val FS_PLACES = 1; const val FS_LIST = 2; const val FS_MKDIR = 4; const val FS_RENAME = 5; const val FS_TRASH = 6
    const val FS_NOENT = 1; const val FS_DENIED = 2; const val FS_EXISTS = 3; const val FS_LINK = 4; const val FS_KIND = 5; const val FS_NAME = 6
    const val FS_FULL = 7; const val FS_NOTRASH = 8; const val FS_BUSY = 20; const val FS_LOCKED = 21; const val FS_REFUSED = 22
    const val FS_SLOW = 23; const val FS_UNAVAILABLE = 25; const val FS_LOST = 26
    const val FE_DIR = 2; const val FE_LINK = 3
    const val FE_HIDDEN = 1; const val FE_BAD = 2; const val FE_TODIR = 4
    const val PLACE_HOME = 1; const val PLACE_DESKTOP = 2; const val PLACE_DOCUMENTS = 3; const val PLACE_DOWNLOADS = 4; const val PLACE_DISK = 5

    const val TW_REFUSED = 1; const val TW_DENIED = 2; const val TW_LINK = 3; const val TW_FULL = 4; const val TW_BAD = 6; const val TW_NAME = 7
    const val TW_KIND = 8; const val TW_GONE = 9; const val TW_CHANGED = 10; const val TW_MANY = 11
    const val TK_WAITING = 1; const val TK_RUNNING = 2; const val TK_PAUSED = 3; const val TK_ASK = 4; const val TK_LOST = 5; const val TK_DONE = 6
    const val TK_STOPPED = 7; const val TK_FAILED = 8
    const val TA_OVER = 1; const val TA_BOTH = 2; const val TA_SKIP = 3
    const val HELD_USER = 1; const val HELD_LOCKED = 2          // (YR_TP_USER, YR_TP_LOCKED)

    const val TERMS_MAX = 4
    const val TV_OPENED = 1; const val TV_BYTES = 2; const val TV_EXIT = 3; const val TV_FAILED = 4; const val TV_LINK = 5; const val TV_SHELLS = 6
    const val TS_MANY = 2; const val TS_GONE = 3; const val TS_LOCKED = 4
    const val TC_DENIED = 20; const val TC_BUSY = 21; const val TC_UNAVAILABLE = 22
}
