/* The service's side of the session process's pipe (host.md): the one libnpf instance, its hooks sent to the session
 * process attached, the session process's calls made on it (proto/npipe.h). With no session process attached, a
 * viewer's request is refused ("unavailable"). */
#ifndef YR_NODE_RELAY_H
#define YR_NODE_RELAY_H

#include "os/ipc.h"
#include "session/node.h"

typedef struct yr_relay yr_relay;

typedef struct {
    uint64_t events, calls, overflows;   /* hooks sent, calls made, session processes dropped for a full queue */
    bool attached;
} yr_relay_stats;

/* c's hooks and u are the relay's (left out) */
yr_relay *yr_relay_open(const yr_node_cfg *c, char *err, size_t errcap);
/* a session process connected: served from now on (one at a time: a new one replaces the old). Takes p */
void yr_relay_attach(yr_relay *r, yr_ipc *p);
/* waits up to ms for the session process attached to go away: true when none is attached */
bool yr_relay_wait_detached(yr_relay *r, int ms);
/* the access password settings each session process is sent first (it may not read the service's folder) */
void yr_relay_set_conf(yr_relay *r, bool has_pw, const uint8_t salt[16], const uint8_t key[32]);
void yr_relay_stats_get(yr_relay *r, yr_relay_stats *s);
yr_node *yr_relay_node(yr_relay *r);
void yr_relay_close(yr_relay *r);

#endif
