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
int yr_chmod_private(const char *path);
/* every file and folder under from copied into to (made when missing), sockets and links left out; existing files kept
 * unless overwrite. 0, or -1 when something could not be copied */
int yr_copy_tree(const char *from, const char *to, int overwrite);
/* the service's folder: only SYSTEM and the administrators (Windows: a protected DACL, inherited by what is in it),
 * root (POSIX: 0700, owned by root when run as root). 0, or -1 */
int yr_dir_lock_system(const char *path);
/* whether path exists (a file or a folder) */
int yr_exists(const char *path);   /* 0600 on POSIX; nothing on Windows (the profile folder is the user's) */

#endif
