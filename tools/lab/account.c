/* yremote-lab account --platform cfg.json --dir D --login name:password [--host] [--seconds N]: the account
 * (libyremote's viewer/account.h) as a phone has it, on a node of its own; --host: as a desktop's window, on this
 * computer's host node, which the login makes the account's. Each change printed (tools/lab/account-check.sh). */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/time.h"
#include "yremote/session/node.h"
#include "yremote/viewer/account.h"

#include <stdio.h>
#include <string.h>
#include <uv.h>

static yr_node *HOST;
static int held;
static yr_node *borrow(void *u, bool *asks) { (void)u; (void)asks; held++; return HOST; }
static void give_back(void *u) { (void)u; held--; }

int lab_account(const lab_opts *o, const yr_node_cfg *nc) {
    char err[200] = "", login[300];
    yb_snprintf(login, sizeof login, "%s", o->login ? o->login : "");
    char *pw = strchr(login, ':');
    if (!nc->platform_json) { fprintf(stderr, "lab account: --platform\n"); return 2; }
    if (pw) *pw++ = 0;
    if (o->acct_host) {
        static const yr_node_hooks none;
        yr_node_cfg c = *nc;
        c.host = true;
        c.hooks = &none;
        c.direct_port = 0;
        HOST = yr_node_open(&c, err, sizeof err);
        if (!HOST) { fprintf(stderr, "lab account: %s\n", err); return 1; }
    }
    yr_account *a = yr_account_open(&(yr_account_cfg){ .data_dir = o->dir, .name = "lab", .thread = true, .borrow = o->acct_host ? borrow : NULL,
                                                       .give_back = give_back });
    if (!a) return 1;
    yr_account_platform(a, nc->platform_json, nc->platform_len);
    if (pw) yr_account_login(a, login, pw);
    else yr_account_link(a);
    yr_account_state was = { .why = -1 }, s;
    static yr_device d[YR_ACCOUNT_DEVICES];
    uint64_t t0 = yr_now_us(), heard = 0;
    int step = 0;
    while (yr_now_us() - t0 < (uint64_t)o->seconds * 1000000u) {
        yr_account_look(a, &s);
        if (s.account != was.account || s.busy != was.busy || s.linking != was.linking || s.why != was.why || strcmp(s.login, was.login) || strcmp(s.url, was.url))
            printf("lab account: account %llu \"%s\" busy %d linking %d url %s why %d %s\n", (unsigned long long)s.account, s.login, s.busy, s.linking, s.url, s.why, s.text);
        was = s;
        uint64_t when;
        bool more;
        int n = yr_account_devices(a, d, YR_ACCOUNT_DEVICES, &more, &when);
        if (when != heard) {
            heard = when;
            printf("lab account: %d computers%s\n", n, more ? " and more" : "");
            for (int i = 0; i < n; i++) printf("lab account: computer %llu online %d\n", (unsigned long long)d[i].number, d[i].online);
            if (when && o->acct_out && !step) { step = 1; yr_account_logout(a); }
        }
        fflush(stdout);
        if (!pw && s.url[0] && !step) { step = 1; yr_account_link_stop(a); }
        if ((!pw && step && !s.linking) || (pw && !s.busy && s.why) || (step && pw && !s.account)) break;
        uv_sleep(50);
    }
    if (HOST) yr_node_close(HOST);
    yr_account_close(a);
    printf("lab account: done%s\n", held ? ", a node NOT given back" : "");
    return held != 0;
}
