/* proto/recent: the list of computers connected to before */
#include "unit.h"
#include "proto/recent.h"
#include "base/util.h"

void test_proto_recent(void) {
    yr_recent_list l;
    memset(&l, 0, sizeof l);
    yr_recent_touch(&l, "Home PC", "192.168.1.33:7300", 100, 1);
    yr_recent_touch(&l, "", "482113905", 200, 2);
    CHECK_EQ(l.n, 2);
    CHECK(!strcmp(l.e[0].target, "482113905") && !strcmp(l.e[0].name, "482113905"));   /* (no name: the target) */
    yr_recent_touch(&l, "Home PC 2", "192.168.1.33:7300", 300, 1);   /* the same target: moved up, not twice */
    CHECK_EQ(l.n, 2);
    CHECK(!strcmp(l.e[0].name, "Home PC 2") && l.e[0].last == 300 && !strcmp(l.e[1].target, "482113905"));
    for (int i = 0; i < YR_RECENT_MAX + 5; i++) {
        char t[32];
        yr_snprintf(t, sizeof t, "10.0.0.%d:7300", i);
        yr_recent_touch(&l, NULL, t, 1000 + i, 0);
    }
    CHECK_EQ(l.n, YR_RECENT_MAX);   /* the cap: the oldest went */
    CHECK(!strcmp(l.e[0].target, "10.0.0.20:7300"));

    static char out[1 << 16];
    size_t k = yr_recent_json(&l, out, sizeof out);
    CHECK(k > 0);
    CHECK(strstr(out, "key") == NULL);
    yr_recent_list m;
    CHECK(yr_recent_parse(out, k, &m) && m.n == l.n && m.e[3].last == l.e[3].last);
    yr_recent_forget(&m, 0);
    CHECK(m.n == YR_RECENT_MAX - 1 && !strcmp(m.e[0].target, "10.0.0.19:7300"));

    /* the outside: not a list, no target, a duplicate, not UTF-8, a negative time */
    CHECK(!yr_recent_parse("{}", 2, &m) && m.n == 0);
    const char *j = "[{\"name\":\"a\"},{\"target\":\"x:1\",\"last\":-5},{\"target\":\"x:1\",\"name\":\"dup\"},"
                    "7,{\"target\":\"y:2\",\"path\":99}]";
    CHECK(yr_recent_parse(j, strlen(j), &m));
    CHECK(m.n == 2 && !strcmp(m.e[0].name, "x:1") && m.e[0].last == 0 && !strcmp(m.e[1].target, "y:2") && m.e[1].path == 0);
    CHECK(!yr_recent_parse(j, 0, &m));
    const char *bad = "[{\"target\":\"\xff\xfe\"}]";   /* (not UTF-8: yyjson refuses the file, the list empty) */
    CHECK(!yr_recent_parse(bad, strlen(bad), &m) && m.n == 0);
}
