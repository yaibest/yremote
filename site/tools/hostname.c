/* The lab's computers register at the platform under this Mac's own name (libnpf's host information). For the pictures
 * they take YREMOTE_LAB_NAME instead: preloaded into them by phone.sh, never part of the program. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int named(char *out, size_t cap) {
    const char *n = getenv("YREMOTE_LAB_NAME");
    if (!n || !cap) return gethostname(out, cap);
    strlcpy(out, n, cap);
    return 0;
}
__attribute__((used, section("__DATA,__interpose"))) static const struct { const void *mine, *theirs; } swap = { (const void *)named, (const void *)gethostname };
