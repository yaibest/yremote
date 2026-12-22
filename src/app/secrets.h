/* Direct keys remembered on this computer (docs/design/device-home.md "本地保存" 3): only when the person ticks
 * "在本机记住直连密钥" (off by default), in the system's own store: the Keychain on macOS, the Credential Manager on
 * Windows; elsewhere none (the key is typed each time). Never in a file of ours. Items are named by the data folder
 * too, so a test's folder never sees the person's. A demo keeps them in memory only. */
#ifndef YR_APP_SECRETS_H
#define YR_APP_SECRETS_H

#include <stdbool.h>
#include <stddef.h>

#define SECRET_MAX 127         /* a key's or password's bytes at most (a longer one is not kept) */
#define SECRET_TARGET 160
#define SECRET_CACHE 64        /* targets whose "is there one" is remembered: past it, the oldest asked again */

void app_secrets_init(const char *data_dir, bool memory_only);
bool app_secrets_available(void);                                  /* this system has a store */
bool app_secret_has(const char *target);                           /* cached: cheap each frame */
bool app_secret_get(const char *target, char *out, size_t cap);    /* out NUL ended; false none */
bool app_secret_put(const char *target, const char *secret);
void app_secret_del(const char *target);
/* the name a target's access password is kept under (its direct key: the target itself). A static buffer */
const char *app_pw_name(const char *target);
/* the passwords an older version kept in a file of ours (saved.json, readable): each into the store, then the file goes;
 * what the store would not take stays in it, for the next start. How many moved */
int app_secrets_take_saved(const char *path);
int app_secrets_clear(void);                                       /* all of this data folder's: how many went */

#endif
