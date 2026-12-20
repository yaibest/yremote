/* os/svc.h on POSIX. macOS: launchd runs the service (a LaunchDaemon, root) and its session process (a LaunchAgent in
 * every logged-in user's Aqua session; host.md). Writing /Library needs root: `sudo YRemote --install-service`. */
#include "os/svc.h"
#include "base/yrutil.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool yr_svc_dispatch(const char *name, int (*run)(void), void (*stop)(void)) {
    (void)name; (void)run; (void)stop;
    return false;   /* (launchd starts the program itself: `--service` runs in the console path) */
}

#ifdef __APPLE__
static bool write_plist(const char *path, const char *label, const char *exe, const char *arg, const char *extra,
                        char *err, size_t errcap) {
    char tmp[512];
    yb_snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) { yb_snprintf(err, errcap, "cannot write %s (root?)", path); return false; }
    fprintf(f, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
               "<plist version=\"1.0\"><dict>\n"
               "<key>Label</key><string>%s</string>\n"
               "<key>ProgramArguments</key><array><string>%s</string><string>%s</string></array>\n"
               "<key>RunAtLoad</key><true/>\n<key>KeepAlive</key><true/>\n%s"
               "</dict></plist>\n", label, exe, arg, extra);
    bool ok = fclose(f) == 0 && rename(tmp, path) == 0;
    if (!ok) yb_snprintf(err, errcap, "cannot write %s", path);
    return ok;
}
#endif

bool yr_svc_install(const char *name, const char *display, const char *exe, char *err, size_t errcap) {
    (void)name; (void)display;
#ifdef __APPLE__
    if (!write_plist("/Library/LaunchDaemons/best.yai.yremote.service.plist", "best.yai.yremote.service", exe, "--service", "",
                     err, errcap))
        return false;
    if (!write_plist("/Library/LaunchAgents/best.yai.yremote.agent.plist", "best.yai.yremote.agent", exe, "--agent",
                     "<key>LimitLoadToSessionType</key><array><string>Aqua</string></array>\n", err, errcap))
        return false;
    if (system("launchctl bootstrap system /Library/LaunchDaemons/best.yai.yremote.service.plist") != 0) {
        yb_snprintf(err, errcap, "launchctl bootstrap failed");
        return false;
    }
    return true;
#else
    (void)exe;
    yb_snprintf(err, errcap, "no service on this system yet");
    return false;
#endif
}

bool yr_svc_uninstall(const char *name, char *err, size_t errcap) {
    (void)name;
#ifdef __APPLE__
    int a = system("launchctl bootout system/best.yai.yremote.service 2>/dev/null");
    (void)a;
    bool ok = unlink("/Library/LaunchDaemons/best.yai.yremote.service.plist") == 0;
    unlink("/Library/LaunchAgents/best.yai.yremote.agent.plist");
    if (!ok) yb_snprintf(err, errcap, "cannot remove the plists (root?)");
    return ok;
#else
    yb_snprintf(err, errcap, "no service on this system yet");
    return false;
#endif
}

bool yr_svc_installed(const char *name) {
    (void)name;
#ifdef __APPLE__
    return access("/Library/LaunchDaemons/best.yai.yremote.service.plist", F_OK) == 0;
#else
    return false;
#endif
}

bool yr_firewall_allow(const char *name, const char *exe, char *err, size_t errcap) {
    (void)name; (void)exe; (void)err; (void)errcap;
    return true;
}

void yr_firewall_remove(const char *name, const char *exe) { (void)name; (void)exe; }

bool yr_svc_restart(const char *name, char *err, size_t errcap) {
    (void)name;
    if (system("launchctl kickstart -k system/best.yai.yremote.service") != 0) {
        yb_snprintf(err, errcap, "launchctl kickstart failed (root?)");
        return false;
    }
    return true;
}
