/* src/app/secrets.c: an older version's saved.json moved into the store, the file gone. In memory; with
 * YREMOTE_TEST_STORE=1 the system's own store too (its items named by the test's folder, taken away after) */
#include "app/secrets.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "secrets_test:%d: %s\n", __LINE__, #x); fails++; } } while (0)

static void put(const char *p, const char *t) { FILE *f = yr_fopen(p, "wb"); if (f) { fputs(t, f); fclose(f); } }

static void once(const char *dir, bool memory) {
    char p[700], out[SECRET_MAX + 1];
    yb_snprintf(p, sizeof p, "%s/saved.json", dir);
    app_secrets_init(dir, memory);
    /* (as yr_saved_json wrote it) */
    put(p, "[{\"target\":\"381642905\",\"pw\":\"correct horse\",\"at\":1},"
           "{\"target\":\"192.168.1.28:7300\",\"pw\":\"\xe5\xaf\x86\xe7\xa0\x81 12345\",\"at\":2}]");
    app_secret_put(app_pw_name("192.168.1.28:7300"), "typed since");
    app_secret_put("192.168.1.28:7300", "DIRECTKEY");
    CHECK(app_secrets_take_saved(p) == 2);
    CHECK(!yr_exists(p));
    CHECK(app_secret_get(app_pw_name("381642905"), out, sizeof out) && !strcmp(out, "correct horse"));
    CHECK(app_secret_get(app_pw_name("192.168.1.28:7300"), out, sizeof out) && !strcmp(out, "typed since"));
    CHECK(app_secret_get("192.168.1.28:7300", out, sizeof out) && !strcmp(out, "DIRECTKEY"));   /* (a key and a password: two items) */
    CHECK(!app_secret_has(app_pw_name("1")));
    CHECK(app_secrets_take_saved(p) == 0);
    put(p, "not json");
    CHECK(app_secrets_take_saved(p) == 0 && !yr_exists(p));
    CHECK(app_secrets_clear() == 3 && !app_secret_has(app_pw_name("381642905")));
}

int secrets_test(void) {
    char dir[600];
    const char *t = getenv("TMPDIR") ? getenv("TMPDIR") : getenv("TEMP");
    yb_snprintf(dir, sizeof dir, "%s/yremote-secrets-test", t ? t : "/tmp");
    yr_mkdir(dir);
    once(dir, true);
    if (getenv("YREMOTE_TEST_STORE")) once(dir, false);
    return fails;
}
