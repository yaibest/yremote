/* One-time grants as a program that makes them uses them (libyremote service/granted.h, viewer/phone.h; docs/grants.md there).
 *
 *   yremote-lab desk     that program's host process: the synthetic screen, the messages on standard input and output; the
 *                        viewers' input is only written to standard error, never put into this computer
 *   yremote-lab grants   starts one, asks it for grants, and goes in with each the way a phone does: straight to its port, and
 *                        by its number with --platform (--login: the node made the account's, its codes real share codes).
 *                        What a grant lets, what it must not, and which no is said. Exit 0: all as it should be */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/files.h"
#include "yremote/proto/grant.h"
#include "yremote/service/granted.h"
#include "yremote/session/tasks.h"
#include "yremote/viewer/phone.h"

#include <uv.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- desk ---- */

static void desk_inject(void *u, const yr_input *e) {
    (void)u;
    if (e->type == YR_IN_BUTTON) fprintf(stderr, "lab desk: button %u %s at %u,%u\n", e->button, e->down ? "down" : "up", e->x, e->y);
    else if (e->type == YR_IN_KEY) fprintf(stderr, "lab desk: key %02x %s\n", e->usage, e->down ? "down" : "up");
    else if (e->type == YR_IN_TEXT) fprintf(stderr, "lab desk: text of %d bytes\n", (int)e->text_len);
}

int lab_desk(const lab_opts *o, const yr_node_cfg *nc) {
    setvbuf(stderr, NULL, _IOLBF, 0);
    yr_granted_opts g = { .dir = nc->data_dir, .platform_json = nc->platform_json, .platform_len = nc->platform_len,
                          .direct_port = (uint16_t)o->port, .psk = nc->psk, .files_dir = o->files_dir, .in_fd = -1, .out_fd = -1,
                          .source = lab_synth_source(o->w, o->h, o->motion), .app_name = "yremote-lab", .inject = desk_inject,
                          .ttl_s = (unsigned)o->ttl };
    return yr_granted_run(&g);
}

/* ---- the desk's program ---- */

#define PORT_OWN 17271                /* an echo on 127.0.0.1 (grant-check.sh: fwd_peer.py serve): what a forwarded port leads to */
#define PORT_HERE ((uint16_t)(T.o->port + 10010))   /* ... and where it is here; the next one: the network's, refused */

static struct {
    uv_loop_t loop;
    uv_process_t proc;
    uv_pipe_t in, out;
    bool up;
    char line[YR_GRANT_MSG_MAX + 1];
    size_t len;
    char give[YR_GRANT_MSG_MAX + 1];  /* the last one */
    char node[512];
    uint32_t id;
} D;
static struct { const lab_opts *o; char *platform; size_t platform_len; bool number; int bad, n; char dir[900]; uint64_t desk_number; } T;

static void spin(int ms) {
    for (uint64_t end = yr_now_us() + (uint64_t)ms * 1000u; yr_now_us() < end; yr_sleep_us(5000)) uv_run(&D.loop, UV_RUN_NOWAIT);
}

static void check(const char *what, bool ok, const char *got) {
    T.n++;
    if (!ok) T.bad++;
    printf("grants: %s: %s: %s%s%s\n", T.number ? "by number" : "straight", what, ok ? "ok" : "FAILED", got && *got ? ": " : "", got ? got : "");
    fflush(stdout);
}

static void on_alloc(uv_handle_t *h, size_t n, uv_buf_t *b) { (void)h; (void)n; static char buf[8192]; *b = uv_buf_init(buf, sizeof buf); }
static void on_line(void) {
    int k = yr_gmsg_parse(D.line, D.len, NULL, NULL, NULL);
    if (k == YR_GMSG_GIVE) yb_snprintf(D.give, sizeof D.give, "%s", D.line);
    if (k == YR_GMSG_NODE) yb_snprintf(D.node, sizeof D.node, "%s", D.line);
}
static void on_out(uv_stream_t *s, ssize_t n, const uv_buf_t *b) {
    (void)s;
    for (ssize_t i = 0; i < n; i++) {
        if (b->base[i] != '\n') { if (D.len + 1 < sizeof D.line) D.line[D.len++] = b->base[i]; continue; }
        D.line[D.len] = 0;
        on_line();
        D.len = 0;
    }
}
static void on_exit_(uv_process_t *p, int64_t code, int sig) { (void)p; (void)code; (void)sig; D.up = false; }
static void on_wrote(uv_write_t *w, int rc) { (void)rc; free(w->data); free(w); }

static void tell(const char *json, size_t n) {
    char *s = yb_malloc(n + 1);
    memcpy(s, json, n);
    s[n] = '\n';
    uv_write_t *w = yb_calloc(1, sizeof *w);
    w->data = s;
    uv_buf_t b = uv_buf_init(s, (unsigned)(n + 1));
    if (uv_write(w, (uv_stream_t *)&D.in, &b, 1, on_wrote)) on_wrote(w, -1);
}

static void desk_end(void) {
    if (D.up) uv_close((uv_handle_t *)&D.in, NULL);   /* (its input ends: so does it) */
    for (int i = 0; i < 100 && D.up; i++) spin(50);
    if (D.up) uv_process_kill(&D.proc, 9);
    spin(100);
}

static bool desk_start(int ttl) {
    static char exe[1024], port[16], life[16], dir[1000];
    size_t n = sizeof exe;
    uv_exepath(exe, &n);
    yb_snprintf(port, sizeof port, "%d", T.o->port);
    yb_snprintf(life, sizeof life, "%d", ttl);
    yb_snprintf(dir, sizeof dir, "%s/desk", T.dir);
    char *args[16];
    int k = 0;
    args[k++] = exe; args[k++] = "desk"; args[k++] = "--port"; args[k++] = port; args[k++] = "--key"; args[k++] = "yremote-lab-grants";
    args[k++] = "--dir"; args[k++] = dir; args[k++] = "--ttl"; args[k++] = life;
    if (T.number) { args[k++] = "--platform"; args[k++] = (char *)(uintptr_t)T.o->platform; }
    args[k] = NULL;
    memset(&D, 0, sizeof D);
    uv_loop_init(&D.loop);
    uv_pipe_init(&D.loop, &D.in, 0);
    uv_pipe_init(&D.loop, &D.out, 0);
    uv_stdio_container_t io[3];
    io[0].flags = UV_CREATE_PIPE | UV_READABLE_PIPE; io[0].data.stream = (uv_stream_t *)&D.in;
    io[1].flags = UV_CREATE_PIPE | UV_WRITABLE_PIPE; io[1].data.stream = (uv_stream_t *)&D.out;
    io[2].flags = UV_INHERIT_FD; io[2].data.fd = 2;
    uv_process_options_t po;
    memset(&po, 0, sizeof po);
    po.file = exe;
    po.args = args;
    po.stdio = io;
    po.stdio_count = 3;
    po.exit_cb = on_exit_;
    if (uv_spawn(&D.loop, &D.proc, &po)) return false;
    D.up = true;
    uv_read_start((uv_stream_t *)&D.out, on_alloc, on_out);
    if (!T.number) { spin(700); return D.up; }
    for (int i = 0; i < 300 && D.up; i++) {
        yr_gnode nd;
        if (yr_gnode_parse(D.node, strlen(D.node), &nd) && nd.number && nd.online) { T.desk_number = nd.number; return true; }
        spin(100);
    }
    return false;
}

/* a grant asked for: the give's line, "" none came */
static const char *ask_for(unsigned perms, const uint8_t *key) {
    yr_gask a;
    memset(&a, 0, sizeof a);
    a.id = ++D.id;
    a.perms = perms;
    if (key) memcpy(a.key, key, sizeof a.key);
    yb_snprintf(a.who, sizeof a.who, "a phone");
    char j[YR_GRANT_MSG_MAX + 1];
    size_t n = yr_gask_json(&a, j, sizeof j);
    D.give[0] = 0;
    tell(j, n);
    for (int i = 0; i < 200 && !D.give[0]; i++) spin(50);
    return D.give;
}

/* ---- a phone ---- */

typedef struct { bool tools; bool regrant; unsigned want, need; const char *give; int port; } how;

static yr_phone *go(const how *h, char *err, size_t cap) {
    yr_phone_way w = { h->give, strlen(h->give), T.number ? T.platform : NULL, T.number ? T.platform_len : 0, T.number ? NULL : "127.0.0.1" };
    static int nth;
    char dir[1000];
    yb_snprintf(dir, sizeof dir, "%s/phone%d", T.dir, T.number ? 1 : ++nth);   /* (by number: one phone; its key is what is let in) */
    yr_mkdir(dir);
    yr_phone_cfg c;
    memset(&c, 0, sizeof c);
    c.data_dir = dir;
    c.name = "a phone";
    c.way = &w;
    c.regrant = h->regrant;
    c.want = h->want;
    c.need = h->need;
    c.tools_only = h->tools;
    return yr_phone_open(&c, err, cap);
}

/* until it is in, refused, or wants another grant; more: not that it is as it was */
static yr_phone_looks until(yr_phone *p, double s) {
    yr_phone_looks l;
    for (uint64_t end = yr_now_us() + (uint64_t)(s * 1e6);;) {
        spin(50);
        yr_phone_look(p, &l);
        if (l.state == YR_VS_LIVE || l.state == YR_VS_REFUSED || l.state == YR_VS_CLOSED || l.wants_grant || yr_now_us() > end) return l;
    }
}

static const char *say(const yr_phone_looks *l) {
    static char b[300];
    yb_snprintf(b, sizeof b, "state %d (%s) no %d grant %#x%s", l->state, l->why, l->refused, l->grant, l->wants_grant ? " wants a grant" : "");
    return b;
}

static void refused(const char *what, const how *h, int no) {
    char err[200] = "";
    yr_phone *p = go(h, err, sizeof err);
    if (!p) { check(what, false, err); return; }
    yr_phone_looks l = until(p, 20);
    check(what, l.state == YR_VS_REFUSED && l.refused == no && !l.grant, say(&l));
    yr_phone_close(p);
}

static int fs_status(yr_phone *p, uint8_t op, const char *path) {   /* the answer's status; -1 none came */
    uint32_t req = yr_viewer_fs(yr_phone_viewer(p), op, path, NULL);
    for (int i = 0; i < 300; i++) {
        for (yr_phone_ev *e; (e = yr_phone_next(p));) {
            int st = e->is_fs && e->fs.req == req && e->fs.status != YR_FS_SLOW ? e->fs.status : -1;
            yr_phone_ev_free(e);
            if (st >= 0) return st;
        }
        spin(50);
    }
    return -1;
}

static bool term_refused(yr_phone *p) {
    yr_viewer_term_open(yr_phone_viewer(p), 80, 24, 0);
    for (int i = 0; i < 200; i++) {
        for (yr_phone_ev *e; (e = yr_phone_next(p));) {
            int k = e->is_fs ? 0 : e->term.kind, why = e->is_fs ? 0 : e->term.why;
            yr_phone_ev_free(e);
            if (k == YR_TV_FAILED) return why == YR_TC_DENIED;
            if (k == YR_TV_OPENED) return false;
        }
        spin(50);
    }
    return false;
}

/* a port of this computer's own (fwd_peer.py's: another program, for ours are never led to): what comes back through PORT_HERE */
static void echo_closed(uv_handle_t *h) { free(h); }
static struct { char got[32]; int len; bool conn; } E;
static void through_read(uv_stream_t *s, ssize_t n, const uv_buf_t *b) {
    (void)s;
    for (ssize_t i = 0; i < n && E.len + 1 < (int)sizeof E.got; i++) E.got[E.len++] = b->base[i];
}
static void through_conn(uv_connect_t *c, int st) {
    E.conn = st == 0;
    if (st) return;
    uv_read_start(c->handle, on_alloc, through_read);
    uv_buf_t o = uv_buf_init("echo\nhello", 10);
    uv_try_write(c->handle, &o, 1);
}
static bool through(void) {
    struct sockaddr_in a;
    uv_ip4_addr("127.0.0.1", PORT_HERE, &a);
    for (int k = 0; k < 20; k++) {
        uv_tcp_t *s = yb_calloc(1, sizeof *s);
        uv_connect_t c;
        memset(&E, 0, sizeof E);
        uv_tcp_init(&D.loop, s);
        uv_tcp_connect(&c, s, (const struct sockaddr *)&a, through_conn);
        for (int i = 0; i < 30 && E.len < 5; i++) spin(50);
        uv_close((uv_handle_t *)s, echo_closed);
        spin(20);
        if (E.len >= 5) return !memcmp(E.got, "hello", 5);
    }
    return false;
}

static bool put_file(yr_phone *p, const char *name) {   /* a file into the host's folder: the same bytes there */
    char from[1100], into[1100], there[1200];
    yb_snprintf(from, sizeof from, "%s/%s", T.dir, name);
    yb_snprintf(into, sizeof into, "%s/into", T.dir);
    yb_snprintf(there, sizeof there, "%s/%s", into, name);
    yr_mkdir(into);
    remove(there);
    FILE *f = fopen(from, "wb");
    for (int i = 0; f && i < 300000; i++) fputc((i * 7 + (i >> 8)) & 255, f);
    if (f) fclose(f);
    const char *one[1] = { from };
    if (!yr_viewer_put(yr_phone_viewer(p), one, 1, into)) return false;
    for (int i = 0; i < 300; i++) {
        spin(50);
        f = fopen(there, "rb");
        if (!f) continue;
        bool same = true;
        int n = 0;
        for (int c; (c = fgetc(f)) != EOF; n++) same &= c == ((n * 7 + (n >> 8)) & 255);
        fclose(f);
        if (n == 300000) return same;
    }
    return false;
}

static void cases(void) {
    char err[200] = "", give[YR_GRANT_MSG_MAX + 1];
    const unsigned all = YR_PERM_ALL, tools = YR_PERM_FS | YR_PERM_FWD, asks = 0x7ff;   /* (a viewer that asks for everything there is) */
    yr_phone_looks l;
    yr_ggive g;
#define GIVE(perms, key) yb_snprintf(give, sizeof give, "%s", ask_for(perms, key))

    /* to look only: the picture and nothing else, whatever is asked for */
    GIVE(YR_PERM_VIEW, NULL);
    yr_phone *p = go(&(how){ .give = give, .want = asks }, err, sizeof err);
    if (!p) { check("to look only", false, err); return; }
    l = until(p, 20);
    check("to look only", l.state == YR_VS_LIVE && l.grant == YR_PERM_VIEW && !l.files && !l.terms, say(&l));
    int st = fs_status(p, YR_FS_PLACES, "");
    check("... its files", st == YR_FS_REFUSED, st == YR_FS_REFUSED ? "refused" : "not refused");
    yr_fwd_rule r = { true, PORT_HERE, PORT_OWN, "127.0.0.1" };
    yr_viewer_fwd_set(yr_phone_viewer(p), 0, &r);
    yr_fwd_looks fl;
    memset(&fl, 0, sizeof fl);
    for (int i = 0; i < 100 && !fl.refused; i++) { spin(50); yr_viewer_fwd_look(yr_phone_viewer(p), &fl); }
    check("... its ports", fl.refused == YR_TOOL_DENIED && !fl.up, fl.refused ? "refused" : "not refused");
    check("... a terminal", term_refused(p), NULL);
    /* used, while the first is still in and after */
    refused("the same grant again", &(how){ .give = give }, YR_NO_USED);
    yr_phone_close(p);
    refused("... and again", &(how){ .give = give }, YR_NO_USED);

    /* everything there was before: the tools are not in it */
    GIVE(all, NULL);
    p = go(&(how){ .give = give, .want = asks }, err, sizeof err);
    l = until(p, 20);
    check("a grant without the tools", l.state == YR_VS_LIVE && !(l.grant & YR_PERM_TOOLS) && (l.grant & YR_PERM_CONTROL), say(&l));
    st = fs_status(p, YR_FS_PLACES, "");
    check("... its files", st == YR_FS_REFUSED, st == YR_FS_REFUSED ? "refused" : "not refused");
    yr_phone_close(p);

    /* a program that asks for more than a grant may carry */
    GIVE(asks, NULL);
    yr_gmsg_parse(give, strlen(give), NULL, &g, NULL);
    p = go(&(how){ .give = give, .want = asks }, err, sizeof err);
    l = until(p, 20);
    check("terminals, the black screen, restarting", g.perms == YR_PERM_GRANTABLE && l.state == YR_VS_LIVE && !(l.grant & (YR_PERM_TERM | YR_PERM_PRIVACY | YR_PERM_POWER)) && (l.grant & tools) == tools, say(&l));
    check("... a terminal", term_refused(p), NULL);
    yr_phone_close(p);

    /* the files and the ports, without the picture */
    GIVE(YR_PERM_VIEW | tools, NULL);
    p = go(&(how){ .give = give, .want = YR_PERM_VIEW | YR_PERM_CONTROL | tools, .need = tools, .tools = true, .regrant = true }, err, sizeof err);
    l = until(p, 20);
    check("the files and the ports, no picture", l.state == YR_VS_LIVE && l.files && l.grant == (YR_PERM_VIEW | tools), say(&l));
    yr_viewer_stats s;
    yr_phone_stats(p, &s);
    check("... its places", fs_status(p, YR_FS_PLACES, "") == YR_FS_OK, NULL);
    check("... a file there", put_file(p, "one.bin"), NULL);
    struct sockaddr_in a;
    yr_viewer_fwd_set(yr_phone_viewer(p), 0, &r);
    check("... a port of its own", through(), NULL);
    yr_fwd_rule lan = { true, PORT_HERE + 1, 80, "192.168.255.254" };
    yr_viewer_fwd_set(yr_phone_viewer(p), 1, &lan);
    uv_tcp_t *t = yb_calloc(1, sizeof *t);
    uv_connect_t tc;
    uv_ip4_addr("127.0.0.1", PORT_HERE + 1, &a);
    spin(300);
    uv_tcp_init(&D.loop, t);
    uv_tcp_connect(&tc, t, (const struct sockaddr *)&a, through_conn);
    memset(&fl, 0, sizeof fl);
    for (int i = 0; i < 100 && !fl.r[1].why; i++) { spin(50); yr_viewer_fwd_look(yr_phone_viewer(p), &fl); }
    uv_close((uv_handle_t *)t, echo_closed);
    yr_viewer_fwd_set(yr_phone_viewer(p), 1, NULL);
    check("... the network around it", fl.r[1].why == YR_FW_LAN, fl.r[1].why == YR_FW_LAN ? "closed" : "not closed");
    check("... a terminal", term_refused(p), NULL);
    yr_phone_stats(p, &s);
    check("... and no picture came", s.frames_in == 0, NULL);
    /* away for long: the way back wants another grant, and the rest goes on with it */
    yr_phone_away(p);
    yr_phone_back(p, 30);
    for (int i = 0; i < 400; i++) { spin(50); yr_phone_look(p, &l); if (l.wants_grant || l.state == YR_VS_REFUSED) break; }
    check("back from away", l.wants_grant && l.state == YR_VS_CONNECTING, say(&l));
    GIVE(YR_PERM_VIEW | YR_PERM_CONTROL | tools, NULL);
    yr_phone_way w = { give, strlen(give), NULL, 0, T.number ? NULL : "127.0.0.1" };
    bool ok = yr_phone_regrant(p, &w, err, sizeof err);
    for (int i = 0; i < 400; i++) { spin(50); yr_phone_look(p, &l); if (l.state == YR_VS_LIVE || l.state == YR_VS_REFUSED) break; }
    check("... with another grant", ok && l.state == YR_VS_LIVE && l.files, ok ? say(&l) : err);
    check("... its port again", through(), NULL);
    check("... a file there", put_file(p, "two.bin"), NULL);
    /* the picture from now on: over the same session, one more grant */
    yr_phone_picture_on(p);
    for (int i = 0; i < 200; i++) { spin(50); yr_phone_look(p, &l); if (l.wants_grant || l.state == YR_VS_REFUSED) break; }
    check("the picture asked for later", l.wants_grant, say(&l));
    GIVE(YR_PERM_VIEW | tools, NULL);
    w.give = give;
    w.give_len = strlen(give);
    ok = yr_phone_regrant(p, &w, err, sizeof err);
    for (int i = 0; i < 400; i++) { spin(50); yr_phone_look(p, &l); yr_phone_stats(p, &s); if ((l.state == YR_VS_LIVE && s.decoded) || l.state == YR_VS_REFUSED) break; }
    check("... with another grant", ok && s.decoded > 0 && !(l.grant & YR_PERM_CONTROL), ok ? say(&l) : err);
    /* and one that lets more, while it is live; then a used one: said, and still to be helped */
    GIVE(all, NULL);
    w.give_len = strlen(give);
    ok = yr_phone_regrant(p, &w, err, sizeof err);
    for (int i = 0; i < 400; i++) { spin(50); yr_phone_look(p, &l); if ((l.state == YR_VS_LIVE && (l.grant & YR_PERM_CONTROL)) || l.state == YR_VS_REFUSED) break; }
    check("another that lets more, while live", ok && l.refused == YR_NO_PERMS && l.state == YR_VS_REFUSED, say(&l));   /* (need: the tools, which this one lacks) */
    GIVE(all | tools, NULL);
    w.give_len = strlen(give);
    ok = yr_phone_regrant(p, &w, err, sizeof err);
    for (int i = 0; i < 400; i++) { spin(50); yr_phone_look(p, &l); if (l.state == YR_VS_LIVE) break; }
    check("... and after a refusal", ok && l.state == YR_VS_LIVE && (l.grant & (YR_PERM_CONTROL | tools)) == (YR_PERM_CONTROL | tools), say(&l));
    yr_phone_close(p);

    /* without cfg.regrant: the used one is given again, and refused */
    GIVE(YR_PERM_VIEW, NULL);
    p = go(&(how){ .give = give }, err, sizeof err);
    l = until(p, 20);
    yr_phone_back(p, 30);
    for (int i = 0; i < 400; i++) { spin(50); yr_phone_look(p, &l); if (l.state == YR_VS_REFUSED) break; }
    check("back from away, no more grants", l.state == YR_VS_REFUSED && l.refused == YR_NO_USED && !strcmp(l.why, "grant"), say(&l));
    yr_phone_close(p);

    /* not enough for this program */
    GIVE(YR_PERM_VIEW, NULL);
    refused("less than it needs", &(how){ .give = give, .need = YR_PERM_FS }, YR_NO_PERMS);
    /* another phone's; one never made; no grant at all */
    uint8_t key[32];
    memset(key, 0x42, sizeof key);
    GIVE(all, key);
    refused("another device's grant", &(how){ .give = give }, YR_NO_KEY);
    GIVE(all, NULL);
    char *tok = strstr(give, "\"token\":\"");
    if (tok) tok[9] = tok[9] == '0' ? '1' : '0';
    refused("a grant never made", &(how){ .give = give }, YR_NO_GRANT);
    p = go(&(how){ .give = "{\"msg\":\"give\",\"ok\":false,\"why\":\"screen\"}" }, err, sizeof err);
    check("a give that is a no", !p && !strcmp(err, "grant: screen"), err);
    p = go(&(how){ .give = "what" }, err, sizeof err);
    check("a give that is none", !p && !strcmp(err, "grant: bad"), err);
#undef GIVE
}

/* the desk's node made the account's, as a program with an account does (ycode-platform's CONTRACT.md 4b): a host of the
 * account's makes a claim code for it */
static struct { uv_mutex_t lock; bool done, ok; char reply[600]; } R;
static void on_reply(void *u, bool ok, const char *reply) {
    (void)u;
    uv_mutex_lock(&R.lock);
    R.done = true;
    R.ok = ok;
    yb_snprintf(R.reply, sizeof R.reply, "%s", reply ? reply : "");
    uv_mutex_unlock(&R.lock);
}
static bool request(yr_node *n, const char *type, const char *json, bool proof) {
    R.done = R.ok = false;
    if (yr_node_request(n, type, json, proof, on_reply, NULL)) return false;
    for (int i = 0; i < 200; i++) {
        spin(50);
        uv_mutex_lock(&R.lock);
        bool d = R.done;
        uv_mutex_unlock(&R.lock);
        if (d) break;
    }
    return R.ok;
}
static bool claimed(const char *login) {
    char err[200] = "", dir[1000], json[400], name[128];
    static const yr_node_hooks none;
    yb_snprintf(dir, sizeof dir, "%s/owner", T.dir);
    yr_mkdir(dir);
    uv_mutex_init(&R.lock);
    yr_node *n = yr_node_open(&(yr_node_cfg){ .data_dir = dir, .host = true, .platform_json = T.platform, .platform_len = T.platform_len, .app_name = "yremote-lab",
                                              .serial_tag = "labowner", .serial_test = true, .hooks = &none }, err, sizeof err);
    if (!n) { printf("grants: the owner's host: %s\n", err); return false; }
    bool on = false;
    for (int i = 0; i < 200 && !on; i++) { spin(50); on = yr_node_number(n, &on) && on; }
    yb_snprintf(name, sizeof name, "%s", login);
    char *pw = strchr(name, ':');
    if (pw) *pw++ = 0;
    yb_snprintf(json, sizeof json, "{\"login\":\"%s\",\"password\":\"%s\"}", name, pw ? pw : "");
    bool ok = request(n, "account_login", json, true);
    for (int i = 0; i < 100 && !yr_node_account(n); i++) spin(50);
    yb_snprintf(json, sizeof json, "{\"kind\":\"desk\",\"number\":\"%llu\"}", (unsigned long long)T.desk_number);
    ok = ok && request(n, "claim_new", json, false);
    char *c = ok ? strstr(R.reply, "\"code\":\"") : NULL;
    if (c) {
        yr_gclaim cl;
        memset(&cl, 0, sizeof cl);
        yb_snprintf(cl.code, sizeof cl.code, "%.*s", (int)strcspn(c + 8, "\""), c + 8);
        size_t k = yr_gclaim_json(&cl, json, sizeof json);
        tell(json, k);
        ok = false;
        for (int i = 0; i < 200 && !ok; i++) { spin(50); yr_gnode nd; ok = yr_gnode_parse(D.node, strlen(D.node), &nd) && nd.account; }
    } else { printf("grants: no claim code: %s\n", R.reply); ok = false; }
    yr_node_close(n);
    return ok;
}

int lab_grants(const lab_opts *o) {
    T.o = o;
    yb_snprintf(T.dir, sizeof T.dir, "%s", o->dir);
    yr_mkdir(T.dir);
    T.number = o->platform != NULL;
    if (T.number) {
        FILE *f = fopen(o->platform, "rb");
        T.platform = yb_malloc(65537);
        T.platform_len = f ? fread(T.platform, 1, 65536, f) : 0;
        if (f) fclose(f);
    }
    if (!desk_start(0)) { printf("grants: the desk did not start\n"); return 1; }
    if (o->login && !claimed(o->login)) { printf("grants: the desk is not the account's\n"); desk_end(); return 1; }
    cases();
    desk_end();
    /* run out before it is used, and never told so by the viewer's own clock: the host says it, or (by number) the code */
    if (!desk_start(2)) { printf("grants: the desk did not start again\n"); return 1; }
    char give[YR_GRANT_MSG_MAX + 1];
    yb_snprintf(give, sizeof give, "%s", ask_for(YR_PERM_ALL, NULL));
    spin(3500);
    refused("run out", &(how){ .give = give }, YR_NO_EXPIRED);
    desk_end();
    printf("grants: %d checks, %d failed\n", T.n, T.bad);
    free(T.platform);
    return T.bad ? 1 : 0;
}
