/* The app's state, shared by main.c (the engines: this computer as a host, the connections, the clipboard) and
 * window.c (the window, docs/design/app.md). Everything here is the UI thread's unless it says otherwise. */
#ifndef YR_APP_H
#define YR_APP_H

#include "host/host.h"
#include "host/source.h"
#include "proto/recent.h"
#include "session/auth.h"
#include "ui/remote_view.h"
#include "viewer/viewer.h"

#include <cui/cui.h>
#include <cui/cui_app.h>
#include <uv.h>

#define CONNS_MAX 8                 /* computers connected to at once (architecture.md "上限") */
#define PROMPT_S 30                 /* a viewer's prompt not answered in this time: refused */

typedef struct {
    bool used;
    yr_viewer *v;
    char name[128];               /* the other computer's name (its welcome's), else what was typed */
    char target[128];             /* what was typed: "address:port" or a number (the recent list's key) */
    yr_remote_view view;
    int state;
    char why[96];
    bool was_live;                /* live once: a later "connecting" is a reconnect (the last picture kept) */
    bool in_recent;               /* put in the recent list (once, when it first went live) */
    char file_line[200];          /* the file going to it now, or the last one (under A.prompt_lock: the files thread) */
    int file_pct;                 /* (under A.prompt_lock) the file going now: 0..100; -1 none going */
    double file_t;                /* (the UI thread's) when file_line last changed: the card fades a while after */
    char file_seen[200];
    /* the picture's rate, from the stats once a second */
    uint64_t rate_frames, rate_bytes;
    double rate_t;
    float fps, mbps;
} conn_ui;

enum { PAGE_HOME = 0, PAGE_CONN, PAGE_ME };   /* the content page: connect, the computer in front, this computer */

typedef struct {
    char dir[1024];
    char *platform;
    size_t platform_len;
    /* this computer */
    bool hosting, hosting_was;
    bool by_service;              /* the service is installed: it hosts (host.md), the window only connects */
    char host_file[200];          /* the last file a viewer sent here (under prompt_lock) */
    yr_host *host;
    yr_source *source;
    char key[24], ip[64], host_err[160];
    char name[128];               /* this computer's name */
    int viewers;                    /* (any thread writes it: under prompt_lock) */
    /* the prompt for a viewer: the decider's thread waits for the person */
    uv_mutex_t prompt_lock;
    uv_cond_t prompt_cv;
    bool prompt_open;
    char prompt_who[160];
    unsigned prompt_answer;         /* YR_PERM_*: 0 refuse */
    bool prompt_done;
    /* (the UI thread's) the prompt's check boxes, from the last answer (<data>/ask-perms); when it showed */
    unsigned ask_perms;
    bool ask_shown;
    double ask_since;
    /* connections */
    conn_ui conns[CONNS_MAX];
    int front;                      /* index into conns, -1 none */
    int page;                       /* PAGE_* */
    char target[128], secret[64], access[128];
    bool want_access;               /* the access password's field shown (the other side has one) */
    yr_recent_list recent;
    bool clip_on;                   /* the clipboard goes both ways (the toolbar's toggle) */
    /* the access password of this computer: its salt and key (never the password), from <data>/access */
    bool has_pw;
    uint8_t pw_salt[YR_SALT], pw_key[YR_PWKEY];
    char new_pw[128];
    bool pw_short, pw_editing;
    /* macOS permissions, asked every 2 s while the page shows them */
    bool screen_ok, inject_ok;
    double perms_t;
    char log_path[1100];
    bool sidebar;
    cui_app *app;
} yr_app;

extern yr_app A;

/* main.c: what the window does */
void app_hosting_set(bool on);
void app_connect(void);                       /* to A.target with A.secret, A.access */
void app_conn_close(int i);
void app_front_set(int i);                    /* -1: none in front */
void app_password_set(const char *pw);        /* this computer's access password (A.pw_short when too short) */
void app_password_clear(void);
void app_key_renew(void);                     /* a new direct key: the old stops working at once */
void app_recent_save(void);
void app_ask_answer(unsigned perms);          /* the prompt answered: perms (0 refused); remembered for the next one */

/* window.c: the whole window, once a frame */
void app_window(cui_ctx *ui, float w, float h);

#endif
