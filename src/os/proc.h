/* Child processes of the service (host.md): its session process, started again when it ends or the console's session
 * changes. proc_posix.c (posix_spawn), proc_win.c (CreateProcess; from a service, CreateProcessAsUser with the
 * service's own SYSTEM token moved to the console's session, so the child can follow the input desktop). */
#ifndef YR_OS_PROC_H
#define YR_OS_PROC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct yr_proc yr_proc;

/* argv[0] is the program's path; NULL ends it. console_session: (Windows, as a service) in the active console session */
yr_proc *yr_proc_start(const char *const *argv, bool console_session, char *err, size_t errcap);
/* waits up to ms: true when it ended (its exit code in *code) */
bool yr_proc_wait(yr_proc *p, int ms, int *code);
void yr_proc_kill(yr_proc *p);   /* the process (and on POSIX its group) */
void yr_proc_free(yr_proc *p);   /* after it ended */

/* the session that owns the physical console now (Windows; elsewhere 0): a change means a new session process */
uint32_t yr_console_session(void);
/* this program's own path into out */
bool yr_self_path(char *out, size_t cap);

#endif
