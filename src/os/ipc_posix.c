/* os/ipc.h on POSIX: a Unix domain socket. name is the socket's path (at most 103 bytes). */
#include "os/ipc.h"
#include "base/util.h"

#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

struct yr_ipc { int fd; };
struct yr_ipc_listener { int fd, wake[2]; char path[108]; };   /* wake: a self-pipe that ends poll */

static bool addr_of(const char *name, struct sockaddr_un *a, char *err, size_t errcap) {
    memset(a, 0, sizeof *a);
    a->sun_family = AF_UNIX;
    if (strlen(name) >= sizeof a->sun_path) { yr_snprintf(err, errcap, "socket path too long"); return false; }
    memcpy(a->sun_path, name, strlen(name));
    return true;
}

yr_ipc_listener *yr_ipc_listen(const char *name, bool system_only, char *err, size_t errcap) {
    (void)system_only;   /* (the file's mode and yr_ipc_peer_ok: root or this user) */
    struct sockaddr_un a;
    if (!addr_of(name, &a, err, errcap)) return NULL;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { yr_snprintf(err, errcap, "socket: %s", strerror(errno)); return NULL; }
    unlink(name);
    mode_t old = umask(077);
    int r = bind(fd, (struct sockaddr *)&a, sizeof a);
    umask(old);
    if (r < 0 || listen(fd, 4) < 0) { yr_snprintf(err, errcap, "bind %s: %s", name, strerror(errno)); close(fd); return NULL; }
    chmod(name, 0600);
    yr_ipc_listener *l = yr_calloc(1, sizeof *l);
    l->fd = fd;
    if (pipe(l->wake) < 0) { yr_snprintf(err, errcap, "pipe: %s", strerror(errno)); close(fd); free(l); return NULL; }
    yr_snprintf(l->path, sizeof l->path, "%s", name);
    return l;
}

yr_ipc *yr_ipc_accept(yr_ipc_listener *l) {
    for (;;) {
        struct pollfd pf[2] = { { l->fd, POLLIN, 0 }, { l->wake[0], POLLIN, 0 } };
        if (poll(pf, 2, -1) < 0) { if (errno == EINTR) continue; return NULL; }
        if (pf[1].revents) return NULL;
        int fd = accept(l->fd, NULL, NULL);
        if (fd >= 0) {
            yr_ipc *p = yr_calloc(1, sizeof *p);
            p->fd = fd;
            return p;
        }
        if (errno != EINTR) return NULL;
    }
}

void yr_ipc_listener_stop(yr_ipc_listener *l) {
    if (l && write(l->wake[1], "x", 1) < 0) { /* (the pipe is ours: cannot fail but for EINTR) */ }
}

void yr_ipc_listener_free(yr_ipc_listener *l) {
    if (!l) return;
    close(l->fd);
    close(l->wake[0]);
    close(l->wake[1]);
    unlink(l->path);
    free(l);
}

yr_ipc *yr_ipc_connect(const char *name, char *err, size_t errcap) {
    struct sockaddr_un a;
    if (!addr_of(name, &a, err, errcap)) return NULL;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { yr_snprintf(err, errcap, "socket: %s", strerror(errno)); return NULL; }
    if (connect(fd, (struct sockaddr *)&a, sizeof a) < 0) {
        yr_snprintf(err, errcap, "connect %s: %s", name, strerror(errno));
        close(fd);
        return NULL;
    }
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    yr_ipc *p = yr_calloc(1, sizeof *p);
    p->fd = fd;
    return p;
}

int yr_ipc_read(yr_ipc *p, void *buf, size_t len) {
    uint8_t *b = buf;
    while (len) {
        ssize_t n = recv(p->fd, b, len, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        b += n;
        len -= (size_t)n;
    }
    return 0;
}

int yr_ipc_write(yr_ipc *p, const void *buf, size_t len) {
    const uint8_t *b = buf;
    while (len) {
#ifdef MSG_NOSIGNAL
        ssize_t n = send(p->fd, b, len, MSG_NOSIGNAL);
#else
        ssize_t n = send(p->fd, b, len, 0);
#endif
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        b += n;
        len -= (size_t)n;
    }
    return 0;
}

bool yr_ipc_peer_ok(yr_ipc *p) {
    uid_t uid;
    gid_t gid;
#if defined(__APPLE__) || defined(__FreeBSD__)
    if (getpeereid(p->fd, &uid, &gid) < 0) return false;
#else
    struct ucred cr;
    socklen_t cl = sizeof cr;
    if (getsockopt(p->fd, SOL_SOCKET, SO_PEERCRED, &cr, &cl) < 0) return false;
    uid = cr.uid;
    gid = cr.gid;
#endif
    (void)gid;
    return uid == 0 || uid == geteuid();
}

void yr_ipc_shutdown(yr_ipc *p) { if (p) shutdown(p->fd, SHUT_RDWR); }

void yr_ipc_close(yr_ipc *p) {
    if (!p) return;
    close(p->fd);
    free(p);
}
