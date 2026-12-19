/* Waking the UI thread's event loop from any thread (a decoded picture, a viewer's prompt). wake_mac.m: an empty
 * application-defined event ends CUI's wait in nextEventMatchingMask. */
#ifndef YR_OS_WAKE_H
#define YR_OS_WAKE_H

#include <stdbool.h>

void yr_wake_ui(void);
/* Windows: CUI's window (cui_app_native_window), once at the start; elsewhere nothing */
void yr_wake_window(void *native);
/* while connected or hosting: the system must not throttle this program (macOS App Nap: timers held back in the
 * background, the other side drops us after 5 s of silence). Elsewhere nothing */
void yr_keep_awake(bool on);
/* someone asks to connect: the system draws the person's eye to this program (macOS: the Dock icon bounces until it is
 * in front; Windows: the taskbar button flashes until the window is). UI thread */
void yr_attention(void);
/* the system's language as a BCP 47 tag ("zh-CN", "en-US") into out */
void yr_locale(char *out, int cap);

#endif
