/* The interface's words: one table, en-US and zh-CN (docs/design/app.md). Views never write words themselves: S(id).
 * (ycode's Fluent subset comes over when the kit does: docs/blockers.md.) */
#ifndef YR_STRINGS_H
#define YR_STRINGS_H

typedef enum {
    STR_APP, STR_THIS_COMPUTER, STR_HOSTING, STR_HOSTING_OFF, STR_ADDRESS, STR_KEY, STR_NUMBER, STR_CODE,
    STR_VIEWERS, STR_NO_VIEWERS, STR_DISCONNECT, STR_CONNECTED, STR_NONE_CONNECTED, STR_CONNECT_TO, STR_HOST_FIELD,
    STR_KEY_FIELD, STR_CONNECT, STR_EMPTY_TITLE, STR_EMPTY_BODY, STR_CONNECTING, STR_ASKING, STR_REFUSED, STR_CLOSED,
    STR_RECONNECTING, STR_ASK_TITLE, STR_ASK_BODY, STR_ALLOW, STR_ALLOW_CONTROL, STR_REFUSE, STR_BEING_VIEWED,
    STR_PATH_P2P, STR_PATH_RELAY, STR_PATH_WS, STR_PATH_NONE, STR_FIT, STR_ACTUAL, STR_NO_SCREEN_PERMISSION,
    STR_SIDEBAR, STR_ACCESS_PW, STR_SET, STR_CLEAR, STR_PW_SHORT, STR_PW_ON, STR_PW_FIELD, STR_BY_SERVICE, STR_COUNT
} str_id;

void strings_init(void);            /* picks the system's language */
const char *S(str_id id);

#endif
