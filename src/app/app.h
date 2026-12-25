/* The app's state, shared by main.c (the engines: this computer as a host, the connections, the clipboard) and
 * window.c (the window, docs/design/app.md). Everything here is the UI thread's unless it says otherwise. */
#ifndef YR_APP_H
#define YR_APP_H

#include "app/cards.h"
#include "app/secrets.h"
#include "yremote/host/host.h"
#include "yremote/host/source.h"
#include "yremote/proto/lists.h"
#include "yremote/proto/recent.h"
#include "yremote/session/auth.h"
#include "yremote/ui/remote_view.h"
#include "yremote/ui/desk.h"
#include "yremote/viewer/viewer.h"

#include <cui/cui.h>
#include <cui/cui_app.h>
#include <uv.h>

#define CONNS_MAX YR_DESK_CONNS      /* computers connected to at once (architecture.md "上限"; the desk's) */
#define TRUST_MAX 64                /* devices this computer lets in without asking: past it, the oldest goes */
#define DEVICE_PAGE 50               /* device_list's rows a page (the platform: at most 50) */
#define DEVICE_PAGES 4               /* pages asked for at most: past them the rest stays unknown (devices_more) */
#define DEVICES_MAX (DEVICE_PAGE * DEVICE_PAGES)
#define RECS_SHOWN 100              /* the record's lines on the page (the file has more) */
#define PROMPT_S 30                 /* a viewer's prompt not answered in this time: refused */

/* a session: libyremote's yr_desk_conn (ui/desk.h); YRemote's own of each, by its slot: A.cx */
typedef yr_desk_conn conn_ui;
typedef struct {
    bool in_recent;               /* put in the recent list (once, when it first went live) */
    char save_pw[128];            /* the access password to remember for target once it is live ("" none) */
    char save_key[SECRET_MAX + 1];   /* the direct key to remember in the system's store once live ("" none: the form's box off) */
    bool save_card;               /* saved as a card once live (the form's box) */
} conn_x;

enum { PAGE_HOME = 0, PAGE_CONN, PAGE_ME, PAGE_NEW };
   /* the content page: the devices' cards, the computer in front, this computer, a new connection's form */
enum { HOME_ALL = 0, HOME_SAVED, HOME_RECENT };   /* the devices page's filter (the sidebar's) */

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
    char prompt_peer[96];           /* who asks, by its key (trusted.json's); "" a direct one */
    unsigned prompt_answer;         /* YR_PERM_*: 0 refuse */
    bool prompt_done;
    /* (the UI thread's) the prompt's check boxes (decisions A3: each prompt starts with see, control, sound); when it showed */
    unsigned ask_perms;
    bool ask_shown;
    double ask_since;
    /* connections */
    yr_desk desk;                   /* the sessions, the front one, the clipboard both ways (libyremote's ui/desk.h) */
    conn_x cx[CONNS_MAX];           /* YRemote's own of each session, by its slot */
    bool focus_target, focus_secret;   /* (the desk's hooks: the connect form's field to take the keys next frame) */
    int page;                       /* PAGE_* */
    char target[128], secret[64], access[128];
    bool want_access;               /* the access password's field shown (the other side has one) */
    yr_recent_list recent;
    yr_card_list cards;             /* <data>/devices.json: the computers saved as cards (device-home.md) */
    int home_filter;                /* HOME_* */
    char search[128];               /* the devices page's search */
    bool demo;                      /* YREMOTE_DEMO: made-up devices and sessions, nothing saved (a look at the design) */
    /* the access password of this computer: its salt and key (never the password), from <data>/access */
    yr_access_conf acc;            /* the access password, my account's devices, the remote tools (<data>/access ...) */
    char new_pw[128];
    int pw_bad;                     /* why the password typed was refused (YR_PW_*, session/auth.h) */
    bool pw_old;                    /* the one set is from before the present rules */
    bool pw_editing;
    bool svc_ready;                 /* A.acc is the service's as it is now, and no run is changing it (app_service_follow): a switch may go by it */
    /* macOS permissions, asked every 2 s while the page shows them */
    bool screen_ok, inject_ok, auto_ok;
    double perms_t;
    yr_records *records;            /* this window's host's record (<data>/records.jsonl); the service keeps its own */
    /* the platform (plans/08 Y1): its config in A.platform; its name and id for the page */
    char plat_name[128], plat_id[17];
    bool plat_has_cred;             /* the config carries a model credential (this computer can get a number) */
    /* the worker (main.c work_run): everything that waits (HTTP, libnpf's thread, the service's pipe). Under
     * A.prompt_lock: what it was asked and what it found */
    struct {
        bool fetch;                 /* asked: the platform's config from fetch_addr */
        char fetch_addr[256];
        bool fetching;
        char fetch_err[200];
        char *fetched;              /* found: a config checked (the UI thread takes it: app_platform_take) */
        size_t fetched_len;
        bool renew;                 /* asked: a new temporary code */
        /* found, each second: this computer on the platform (the window's host, or the service's) */
        uint64_t number, account;
        bool online;
        int refused;                /* YR_REFUSED_*: why the platform will not have this computer now (not online) */
        char refused_why[96];       /* libnpf's words for it */
        char code[160];
        /* the account (plans/08 Y3, Y4): the window's account node is the worker's own */
        char *plat_copy;            /* the platform's config for it (a copy, given at each change; NULL: none) */
        uint32_t plat_gen;          /* bumped at each change: the worker opens its node again */
        bool login, logout;         /* asked */
        char login_name[128], login_pw[128];
        bool logging_in;
        char login_err[200];
        uint64_t acct;              /* the account logged in on the window's node (0 none) */
        char acct_login[128];       /* its login name, as account_get says */
        yr_device devices[DEVICES_MAX];   /* the account's YRemote computers (device_list, up to DEVICE_PAGES pages) */
        int ndevices;
        bool devices_more;          /* more than DEVICES_MAX: those past it unknown */
        /* (the listing going: its pages gathered here, then all at once into devices; a reply of an older listing,
         * or from before a change of platform or account, is dropped by its seq) */
        yr_device pending[DEVICES_MAX];
        int npending, pages;
        uint32_t list_seq;
        char page_next[YR_CURSOR_MAX];   /* the next page to ask for ("" none) */
        uint64_t devices_us;        /* when the list came (yr_now_us; 0 never): the devices page's "updated" */
        bool list_now;              /* asked: list them again now */
        bool link;                  /* asked: the browser login (the platform's link) */
        bool linking;
        char link_url[300];         /* found: the page to open (the UI thread opens it once: link_opened) */
        char link_code[16];         /* the code the page shows, to compare */
        bool link_opened;
        /* the background service (the window's buttons): runs of this program as an administrator (os/admin.h) */
        unsigned admin_want;        /* asked: ADMIN_* bits, run in that order */
        int admin_running;          /* the one running now (ADMIN_*), 0 none */
        int admin_last;             /* the last one run, and how it ended: 0 fine, 1 refused, 2 failed */
        int admin_end;
        char admin_err[200];
        unsigned tools_want;       /* ADMIN_TOOLS: what to open, and how far the ports go */
        bool lan_want;
        yr_access_conf svc_acc;    /* the service's own (over its pipe): what the page shows */
        bool svc_acc_known;        /* it came, and the pipe it came over is still there */
        /* who is here (the window's host's, or the service's), and what the person asked for them (slot, YR_PERM_* or 0
         * ended): the worker's to pass on */
        yr_who who[YR_WHO_MAX];
        int nwho;
        struct { int slot; unsigned perms; } end[8];
        int nend;
        /* the record's newest lines, read each second while the page shows them (recs_want: when it last did) */
        uint64_t recs_want;
        yr_rec recs[RECS_SHOWN];
        int nrecs;
        bool recs_clear;
        bool svc_installed;         /* found: the service is installed (the UI thread follows it: A.by_service) */
    } W;
    uv_mutex_t host_lock;           /* A.host while the worker reads its node (app_hosting_set takes it to close) */
    yr_node *svc;                   /* the service's instance over its window pipe (by_service), for its number and code */
    yr_trust trusted[TRUST_MAX];    /* <data>/trusted.json (under A.prompt_lock: libnpf's thread reads it) */
    int ntrusted;
    bool remember;                  /* the form's "remember the access password" */
    bool remember_key;              /* the form's "remember the direct key on this computer" (off each time: device-home.md) */
    unsigned open_tab;             /* the next connection's first tab (YR_DTAB_*; 0 the picture), when it is to open_tab_for */
    char open_tab_for[128];
    bool save_card_now;             /* the form's "save as a card" */
    bool ask_trust;                 /* the prompt's "don't ask this device again" */
    bool sidebar;
    yr_keymap keymap;             /* <data>/keymap.txt: what a key here is sent as (the settings' key mapping) */
    int km_capture;               /* the settings recording a pair: 1 the key to change, 2 what it is sent as; 0 not */
    uint16_t km_from;
    cui_app *app;
} yr_app;

extern yr_app A;

/* main.c: what the window does */
void app_hosting_set(bool on);
void app_connect(void);                       /* to A.target with A.secret, A.access */
void app_conn_close(int i);
void app_conn_close_later(int i);             /* from the window's build: closed after the frame (the frame uses it) */
void app_conn_reopen(int i, bool relay);      /* the same computer again (relay: through the relay only, this time) */
void app_front_set(int i);                    /* -1: none in front */
void app_password_set(const char *pw);        /* this computer's access password (A.pw_bad: refused, why) */
void app_password_clear(void);
bool app_wake_can(int recent);      /* wake_page.c: that recent computer's card is known: it can be started */
void app_wake(int recent);
void app_wake_frame(cui_ctx *ui);
void app_power_ask(void);           /* macOS asks the person whether this program may restart this Mac */
void app_tools_set(unsigned tools, bool fwd_lan);   /* the remote tools opened here (YR_PERM_TOOLS bits; off by default) */
void app_owner_free_set(bool on);             /* my account's devices need no access password (off by default) */
void app_key_renew(void);                     /* a new direct key: the old stops working at once */
void app_recent_save(void);
void app_cards_save(void);
bool app_host_reenroll(void);                 /* this computer enrols again (its number back from another key) */
void app_local_clear(void);                   /* the recent list, the cards and their notes gone (not the credentials) */
int app_credentials_clear(void);              /* the direct keys and access passwords remembered here gone: how many */                    /* A.cards into <data>/devices.json (not in a demo) */
void app_demo_init(void);                      /* demo.c (YREMOTE_DEMO): made-up devices, cards and sessions */
void app_demo_open(const char *target, const char *name);   /* a made-up session to it */
void app_demo_frame(void);                     /* each frame: a demo session's connecting ends */
const yr_device *app_demo_devices(int *n);     /* the account's computers in a demo (n 0 when not one) */
void app_ask_answer(unsigned perms);          /* the prompt answered: perms (0 refused; A.ask_trust: remembered) */
void app_platform_fetch(const char *addr);     /* the worker fetches the config at this address (A.W.fetch_err) */
void app_platform_take(void);                  /* the UI thread: a fetched config saved and used (hosting again) */
void app_platform_clear(void);
void app_code_renew(void);                     /* a new temporary code (the worker sets it) */
void app_login(const char *login, const char *password);   /* the worker logs in (the window's node and this computer's) */
void app_logout(void);
void app_link_login(void);                     /* the browser login: the worker gets a page, polls, logs in with its claim */
void app_trust_forget(int i);
enum { ADMIN_INSTALL = 1, ADMIN_UNINSTALL = 2, ADMIN_PASSWORD = 4, ADMIN_PLATFORM = 8,
       ADMIN_OWNER_FREE = 16, ADMIN_OWNER_PW = 32, ADMIN_TOOLS = 64, ADMIN_RECORDS = 128 };   /* my account's devices: no access password; the password too */
void app_admin(unsigned what);                 /* the worker runs this program as an administrator for these (ADMIN_*) */
void app_service_follow(void);                 /* the UI thread, each frame: A.by_service after the worker's look */
void app_saved_note(int slot);               /* the UI thread: c went live; its password remembered when asked */

void app_copy_text(const char *text);
void app_desk_init(void);                         /* A.desk (main.c: its hooks) */
void app_rename_session(int slot);                /* (window.c) the rename dialog for a session's computer */
void app_demo_paint(void *u, cui_ctx *ui, cui_rect r, const yr_desk_conn *c);   /* (window.c) a demo session's picture */
void app_keymap_save(void);                     /* A.keymap into <data>/keymap.txt */          /* onto the clipboard (not sent to the other side as a change of ours) */

void app_viewer_end(int slot, unsigned perms);  /* a viewer here: perms taken back (YR_PERM_*), 0 its connection ended */
void app_records_clear(void);
void app_when_text(int64_t t, char *out, size_t cap);   /* (window.c) "12:30", "yesterday", "12-20" */
void app_record_section(cui_ctx *ui, bool can_clear);   /* record_page.c */

/* tray.c: the tray icon beside the window */
void app_tray_init(void);
void app_tray_frame(void);
bool app_tray_keep(void);                      /* the window closed: true when YRemote goes on in the tray */
void app_tray_close(void);

/* window.c: the whole window, once a frame */
void app_window(cui_ctx *ui, float w, float h);

#endif
