#include "os/fs.h"

#include <errno.h>
#include <sys/stat.h>

int yr_mkdir(const char *path) { return mkdir(path, 0700) == 0 || errno == EEXIST ? 0 : -1; }
FILE *yr_fopen(const char *path, const char *mode) { return fopen(path, mode); }
int yr_rename(const char *from, const char *to) { return rename(from, to); }
int yr_chmod_private(const char *path) { return chmod(path, 0600); }
