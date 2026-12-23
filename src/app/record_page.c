/* "Who connected to this computer" (docs/design/security.md "记录"): the record's newest lines on this computer's page.
 * The worker (main.c) reads them, from the service or this window's own host's. */
#include "app/app.h"
#include "app/strings.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/time.h"
#include "yremote/proto/access.h"

#include <string.h>

#undef small   /* (Windows: rpcndr.h) */
#include <ykit/kit.h>

static const char *way_text(int way) {
    switch (way) {
    case YR_WAY_PASSWORD: return S(STR_rec_by_password);
    case YR_WAY_OWNER: return S(STR_rec_by_owner);
    case YR_WAY_TRUSTED: return S(STR_rec_by_trusted);
    case YR_WAY_ASK: return S(STR_rec_by_ask);
    case YR_WAY_GRANT: return S(STR_rec_by_grant);
    default: return "";
    }
}

static const char *base_of(const char *path) {
    const char *b = path;
    for (const char *p = path; *p; p++) if ((*p == '/' || *p == '\\') && p[1]) b = p + 1;
    return b;
}

/* what happened, and the small print under it */
static void record_text(const yr_rec *r, char *t, size_t cap, char *d, size_t dcap) {
    const char *who = r->name[0] ? r->name : r->peer[0] ? r->peer : "?";
    char len[32] = "", size[32] = "", perms[200] = "";
    kit_duration_text(len, sizeof len, r->secs > 1000000 ? 1000000 : (int)r->secs);
    yr_desk_size_text(size, sizeof size, r->bytes);
    yr_desk_perms_text(perms, sizeof perms, r->perms & ~(unsigned)(YR_PERM_VIEW | YR_PERM_LOGIN));
    d[0] = 0;
    switch (r->kind) {
    case YR_REC_START:
        SF(t, cap, STR_rec_start, KIT_TS("who", who));
        yb_snprintf(d, dcap, "%s%s%s%s%s", way_text(r->way), r->peer[0] && strcmp(r->peer, "-") ? " · " : "", strcmp(r->peer, "-") ? r->peer : "",
                    perms[0] ? " · " : "", perms);
        break;
    case YR_REC_END: SF(t, cap, STR_rec_end, KIT_TS("who", who), KIT_TS("time", len)); break;
    case YR_REC_FILE:
        SF(t, cap, r->why[0] ? STR_rec_file_bad : r->out ? STR_rec_file_out : STR_rec_file_in, KIT_TS("who", who), KIT_TS("what", base_of(r->what)));
        yb_snprintf(d, dcap, "%s · %s", size, r->what);
        break;
    case YR_REC_FILES:
        SF(t, cap, r->out ? STR_rec_files_out : STR_rec_files_in, KIT_TS("who", who), KIT_TN("n", r->count));
        yb_snprintf(d, dcap, "%s", size);
        break;
    case YR_REC_TRASH: SF(t, cap, STR_rec_trash, KIT_TS("who", who), KIT_TS("what", base_of(r->what))); yb_snprintf(d, dcap, "%s", r->what); break;
    case YR_REC_RENAME:
        SF(t, cap, STR_rec_rename, KIT_TS("who", who), KIT_TS("what", base_of(r->what)), KIT_TS("to", r->name2));
        yb_snprintf(d, dcap, "%s", r->what);
        break;
    case YR_REC_MKDIR: SF(t, cap, STR_rec_mkdir, KIT_TS("who", who), KIT_TS("what", base_of(r->what))); yb_snprintf(d, dcap, "%s", r->what); break;
    case YR_REC_TERM: 
        if (r->out) SF(t, cap, STR_rec_term_open, KIT_TS("who", who));
        else SF(t, cap, STR_rec_term, KIT_TS("who", who), KIT_TS("time", len));
        yb_snprintf(d, dcap, "%s", r->what);
        break;
    case YR_REC_FWD:
        if (r->why[0]) {   /* (session/fwd.h's: service/user_host.c fwd_did) */
            SF(t, cap, STR_rec_fwd_no, KIT_TS("who", who), KIT_TS("what", r->what));
            yb_snprintf(d, dcap, "%s", S(!strcmp(r->why, "lan") ? STR_rec_fwd_lan : !strcmp(r->why, "ours") ? STR_rec_fwd_ours : !strcmp(r->why, "many") ? STR_rec_fwd_many : STR_rec_fwd_public));
            break;
        }
        SF(t, cap, STR_rec_fwd, KIT_TS("who", who), KIT_TS("what", r->what));
        SF(d, dcap, STR_rec_fwd_d, KIT_TN("n", r->count), KIT_TS("size", size));
        break;
    case YR_REC_PRIVACY: SF(t, cap, STR_rec_privacy, KIT_TS("who", who), KIT_TS("time", len)); break;
    case YR_REC_TAKEN: SF(t, cap, STR_rec_taken, KIT_TS("who", who), KIT_TS("what", perms)); break;
    case YR_REC_LOCKED:
        SF(t, cap, STR_rec_wrong, KIT_TS("who", who));
        if (r->secs) SF(d, dcap, STR_rec_locked, KIT_TS("time", len));
        break;
    case YR_REC_POWER:
        if (!strcmp(r->what, "wake")) { SF(t, cap, STR_rec_wake, KIT_TS("who", who)); yb_snprintf(d, dcap, "%s", r->name2); break; }
        SF(t, cap, !strcmp(r->what, "shutdown") ? STR_rec_shutdown : !strcmp(r->what, "logout") ? STR_rec_logout : STR_rec_restart, KIT_TS("who", who));
        if (r->why[0]) yb_snprintf(d, dcap, "%s", S(!strcmp(r->why, "failed") ? STR_rec_power_failed : !strcmp(r->why, "taken back") ? STR_rec_power_back : STR_rec_power_stopped));
        break;
    default: yb_snprintf(t, cap, "?"); break;
    }
}

void app_record_section(cui_ctx *ui, bool can_clear) {
    static yr_rec r[RECS_SHOWN];
    static bool all, confirm;
    uv_mutex_lock(&A.prompt_lock);
    A.W.recs_want = yr_now_us();   /* (looked at now: the worker reads them each second meanwhile) */
    int n = A.W.nrecs;
    memcpy(r, A.W.recs, (size_t)n * sizeof r[0]);
    uv_mutex_unlock(&A.prompt_lock);
    kit_section(ui, S(STR_sec_record)) {
        if (!n) kit_setting_empty(ui, S(STR_rec_none));
        for (int i = 0; i < n && (all || i < 5); i++) {
            char id[24], t[500], d[800], when[32] = "";
            record_text(&r[i], t, sizeof t, d, sizeof d);
            app_when_text(r[i].t, when, sizeof when);
            yb_snprintf(id, sizeof id, "rec-%d", i);
            kit_setting_begin_ex(ui, id, t, &(kit_setting_opts){ .description = d[0] ? d : NULL });
            kit_text(ui, when, .tone = KIT_TONE_DIM, .nowrap = true);
            kit_setting_end(ui);
        }
        if (n) {
            kit_setting_begin_ex(ui, "rec-more", "", &(kit_setting_opts){ 0 });
            if (n > 5 && kit_button(ui, "rec-all", S(all ? STR_rec_less : STR_rec_more), KIT_BUTTON_GHOST, true)) all = !all;
            if (kit_button(ui, "rec-clear", S(STR_clear), KIT_BUTTON_GHOST, can_clear)) confirm = true;
            kit_setting_end(ui);
        }
        kit_section_note(ui, S(STR_rec_note));
    }
    if (confirm) {
        bool open = true;
        kit_dialog(ui, S(STR_rec_clear), &open, .width = 380, .description = S(STR_rec_clear_d)) {
            kit_dialog_footer(ui) {
                cui_box(ui, .width = CUI_FILL) {}
                if (kit_button(ui, "rec-no", S(STR_cancel), KIT_BUTTON_GHOST, true)) open = false;
                if (kit_button(ui, "rec-yes", S(STR_confirm_clear), KIT_BUTTON_DANGER, true)) { app_records_clear(); open = false; }
            }
        }
        if (!open) confirm = false;
    }
}
