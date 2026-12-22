/* src/app/cards.c: devices.json read back as written, its caps, files that are not ours (tests/run.sh) */
#include "app/cards.h"
#include "yremote/base/yrutil.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "cards_test:%d: %s\n", __LINE__, #x); fails++; } } while (0)

int secrets_test(void);   /* tests/secrets_test.c */

int main(void) {
    fails += secrets_test();
    static yr_card_list l, m;
    static char json[CARDS_FILE_MAX];
    CHECK(yr_cards_add(&l, "381642905", "办公室工作站", 100));
    CHECK(yr_cards_add(&l, "192.168.1.28:7300", "", 200));
    CHECK(!yr_cards_add(&l, "", "x", 1));
    CHECK(yr_cards_add(&l, "381642905", "新名字", 300) && l.n == 2 && l.e[0].saved == 100);   /* (once a target) */
    yb_snprintf(l.e[1].note, sizeof l.e[1].note, "会议室");
    size_t n = yr_cards_json(&l, json, sizeof json);
    CHECK(n > 0);
    CHECK(yr_cards_parse(json, n, &m) && m.n == 2);
    CHECK(!strcmp(m.e[0].name, "新名字") && !strcmp(m.e[1].note, "会议室") && m.e[1].saved == 200);
    /* the cap: one more refused, the file still read back whole */
    memset(&l, 0, sizeof l);
    for (int i = 0; i < CARDS_MAX; i++) { char t[32]; snprintf(t, sizeof t, "%d", 100000 + i); CHECK(yr_cards_add(&l, t, "", i)); }
    CHECK(!yr_cards_add(&l, "1", "", 0));
    n = yr_cards_json(&l, json, sizeof json);
    CHECK(n > 0 && yr_cards_parse(json, n, &m) && m.n == CARDS_MAX);
    /* not ours: nothing */
    static const char *bad[] = { "", "[]", "{}", "{\"version\":2,\"cards\":[]}", "{\"version\":1,\"cards\":{}}", "nul\0l",
                                 "{\"version\":1,\"cards\":[{\"target\":\"\"},{\"target\":5},{\"target\":\"a\"},{\"target\":\"a\"}]}" };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        bool ok = yr_cards_parse(bad[i], strlen(bad[i]), &m);
        if (i < 6) CHECK(!ok && m.n == 0);
        else CHECK(ok && m.n == 1);   /* (empty, not a string, a second "a": dropped) */
    }
    CHECK(!yr_cards_parse(json, CARDS_FILE_MAX + 1, &m));
    /* a name for one not saved: kept unpinned, saved later keeps it, unsaved keeps the name, cleared goes */
    memset(&l, 0, sizeof l);
    CHECK(yr_cards_rename(&l, "821670453", "小陈的电脑", 5) && l.n == 1 && !l.e[0].pinned && yr_cards_pinned(&l) == 0);
    CHECK(!strcmp(yr_cards_note(&l, "821670453"), "小陈的电脑") && !yr_cards_note(&l, "1")[0]);
    n = yr_cards_json(&l, json, sizeof json);
    CHECK(n > 0 && yr_cards_parse(json, n, &m) && m.n == 1 && !m.e[0].pinned && !strcmp(m.e[0].note, "小陈的电脑"));
    CHECK(yr_cards_add(&l, "821670453", "", 9) && l.n == 1 && l.e[0].pinned && !strcmp(l.e[0].note, "小陈的电脑"));
    yr_cards_unpin(&l, 0);
    CHECK(l.n == 1 && !l.e[0].pinned);
    CHECK(yr_cards_rename(&l, "821670453", "", 9) && l.n == 0);
    CHECK(yr_cards_add(&l, "5", "", 1));
    yr_cards_unpin(&l, 0);
    CHECK(l.n == 0);   /* (no name: the star off, gone) */
    const char *old = "{\"version\":1,\"cards\":[{\"target\":\"7\"},{\"target\":\"8\",\"pinned\":false}]}";
    CHECK(yr_cards_parse(old, strlen(old), &m) && m.n == 1 && m.e[0].pinned);   /* (no field: saved; unpinned, no name: dropped) */
    memset(&l, 0, sizeof l);
    for (int i = 0; i < CARDS_MAX; i++) { char t[32]; snprintf(t, sizeof t, "%d", 100000 + i); yr_cards_add(&l, t, "", i); }
    yr_cards_remove(&l, 0);
    CHECK(l.n == CARDS_MAX - 1 && !strcmp(l.e[0].target, "100001"));
    if (!fails) printf("cards_test ok\n");
    return fails != 0;
}
