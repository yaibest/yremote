/* Running as the system's service (host.md "开机自启"): Windows' service control manager (svc_win.c), launchd on
 * macOS (svc_posix.c writes the LaunchDaemon and LaunchAgent plists). */
#ifndef YR_OS_SVC_H
#define YR_OS_SVC_H

#include <stdbool.h>
#include <stddef.h>

/* Windows: hands this thread to the service manager, run() on its thread until stop() makes it return. false at once
 * when the program was not started by the service manager (a console run), and everywhere else */
bool yr_svc_dispatch(const char *name, int (*run)(void), void (*stop)(void));

/* installs the service to start at boot: exe is this program; it runs `exe --service`. Needs an administrator / root */
bool yr_svc_install(const char *name, const char *display, const char *exe, char *err, size_t errcap);
bool yr_svc_uninstall(const char *name, char *err, size_t errcap);
/* the service is installed (the window then leaves hosting to it) */
bool yr_svc_installed(const char *name);

#endif
