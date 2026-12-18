/* Files: the few the app touches itself (its data folder). Paths are UTF-8 on every system. */
#ifndef YR_OS_FS_H
#define YR_OS_FS_H

#include <stdio.h>

/* makes the folder (0700 on POSIX), fine when it is there: 0, or -1 */
int yr_mkdir(const char *path);
/* fopen with a UTF-8 path */
FILE *yr_fopen(const char *path, const char *mode);
/* rename over an existing file (the write-aside-then-rename of CLAUDE.md): 0, or -1 */
int yr_rename(const char *from, const char *to);
int yr_chmod_private(const char *path);   /* 0600 on POSIX; nothing on Windows (the profile folder is the user's) */

#endif
