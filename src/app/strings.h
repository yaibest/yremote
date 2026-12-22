/* The interface's words (docs/design/app.md), through YKit's i18n (ykit/i18n.h, G7): the messages are in
 * src/app/locales/<tag>/yremote.ftl (en-US the source, zh-CN), turned into src/app/tr_ids.h and tr_table.c by YKit's
 * gen-i18n.py (tools/gen-i18n.sh; the generated files are not edited). Views never write words themselves:
 *   S(STR_connect)                                              a message without variables
 *   SF(buf, sizeof buf, STR_file_sent, KIT_TS("name", n))       one with variables (KIT_TS a string, KIT_TN a number) */
#ifndef YR_STRINGS_H
#define YR_STRINGS_H

#include "app/tr_ids.h"

typedef int str_id;

void strings_init(void);            /* the system's language (yr_locale) for YRemote's words and YKit's */
#define S(id) kit_tr(&kit_tr_yremote, (id))
#define SF__N(...) ((int)(sizeof((const kit_targ[]){ __VA_ARGS__ }) / sizeof(kit_targ)))
#define SF(out, cap, id, ...) kit_tr_fmt((out), (cap), &kit_tr_yremote, (id), SF__N(__VA_ARGS__), (const kit_targ[]){ __VA_ARGS__ })

#endif
