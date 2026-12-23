/* The viewer's file tools in the lab (docs/design/tools.md): --put FROM --into DIR (the host's), --get FROM --into DIR (this
 * side's), FROM a file or a folder; --answer over|both|skip for what is there already; --fs-list DIR: how many, how long.
 * The view ends when all of it has. */
#include "lab.h"
#include "yremote/viewer/viewer.h"

#include <stdio.h>
#include <string.h>

static struct { uint32_t put, get; uint64_t t0; volatile bool listed; int entries, said[2]; bool begun; } LT;

void lab_fs_reply(void *u, const yr_fs_reply *r) {
    (void)u;
    size_t at = 0;
    yr_fs_entry e;
    if (r->op != YR_FS_LIST) return;
    while (yr_fs_entry_next(r, &at, &e)) LT.entries++;
    if (r->more) return;
    printf("lab view: listed %d entries (%u more) in %.0f ms, status %d\n", LT.entries, r->left_out, (double)(yr_now_us() - LT.t0) / 1000, r->status);
    fflush(stdout);
    LT.listed = true;
}

bool lab_tasks_wanted(const lab_opts *o) { return o->put || o->get || o->fs_list; }

/* once live: true when all is over */
bool lab_tasks_tick(yr_viewer *v, const lab_opts *o) {
    if (!LT.begun) {
        LT.begun = true;
        LT.t0 = yr_now_us();
        if (o->fs_list) yr_viewer_fs(v, YR_FS_LIST, o->fs_list, NULL);
        if (o->put) LT.put = yr_viewer_put(v, &o->put, 1, o->into);
        if (o->get) LT.get = yr_viewer_get(v, &o->get, 1, o->into);
        if ((o->put && !LT.put) || (o->get && !LT.get)) { fprintf(stderr, "lab view: no task\n"); return true; }
    }
    static yr_task_info l[YR_TASKS_KEEP];
    static const char *const names[] = { "", "waiting", "running", "paused", "asks", "lost", "done", "stopped", "failed" };
    int n = yr_tasks_list(yr_viewer_tasks(v), l, YR_TASKS_KEEP);
    bool over = !o->fs_list || LT.listed;
    for (int i = 0; i < n; i++) {
        const yr_task_info *k = &l[i];
        if (k->state == YR_TK_ASK && o->answer) yr_tasks_answer(yr_viewer_tasks(v), k->id, (uint8_t)o->answer);
        int *said = &LT.said[k->id == LT.get];
        if (*said != k->state) {
            *said = k->state;
            printf("lab view: task %s %s after %.2f s: %u of %u files, %llu of %llu bytes, %u same, %u skipped, %u failed, %u there already%s%s\n",
                   k->out ? "put" : "get", names[k->state], (double)(yr_now_us() - LT.t0) / 1e6, k->files, k->files_all,
                   (unsigned long long)k->bytes, (unsigned long long)k->bytes_all, k->same, k->skipped, k->failed, k->conflicts,
                   k->why ? ", " : "", k->why ? yr_tw_text(k->why) : "");
            fflush(stdout);
        }
        over = over && (k->state >= YR_TK_DONE || (k->state == YR_TK_ASK && !o->answer));
    }
    return over && n == (o->put != NULL) + (o->get != NULL);
}
