/* Waking the UI thread's event loop from any thread (a decoded picture, a viewer's prompt). wake_mac.m: an empty
 * application-defined event ends CUI's wait in nextEventMatchingMask. */
#ifndef YR_OS_WAKE_H
#define YR_OS_WAKE_H

void yr_wake_ui(void);
/* the system's language as a BCP 47 tag ("zh-CN", "en-US") into out */
void yr_locale(char *out, int cap);

#endif
