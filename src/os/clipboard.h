/* The system clipboard's text (docs/design/input.md "剪贴板"). clipboard_mac.m: NSPasteboard. */
#ifndef YR_OS_CLIPBOARD_H
#define YR_OS_CLIPBOARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* a number that changes whenever anything copies (cheap: poll it) */
int64_t yr_clip_count(void);
/* the text, at most cap - 1 bytes (cut at a character), NUL ended: its length; -1 when there is no text, or it is
 * marked concealed (a password manager's "do not sync") */
int yr_clip_text(char *out, size_t cap);
/* sets the text; returns the count after it (to tell this change from the person's) */
int64_t yr_clip_set_text(const char *text, size_t len);

#endif
