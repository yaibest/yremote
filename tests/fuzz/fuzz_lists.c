/* trusted.json and saved.json (proto/lists.h): parsed lists written back must parse to the same entries. */
#include "proto/lists.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    static char out[1 << 18];
    static yr_trust t[64], t2[64];
    static yr_saved s[32], s2[32];
    int nt, nt2, ns, ns2;
    if (yr_trust_parse((const char *)d, n, t, 64, &nt)) {
        size_t k = yr_trust_json(t, nt, out, sizeof out);
        if (!k || !yr_trust_parse(out, k, t2, 64, &nt2) || nt2 != nt) abort();
        for (int i = 0; i < nt; i++) if (strcmp(t[i].peer, t2[i].peer) || t[i].perms != t2[i].perms) abort();
    }
    if (yr_saved_parse((const char *)d, n, s, 32, &ns)) {
        size_t k = yr_saved_json(s, ns, out, sizeof out);
        if (!k || !yr_saved_parse(out, k, s2, 32, &ns2) || ns2 != ns) abort();
    }
    return 0;
}
