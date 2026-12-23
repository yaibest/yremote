#!/usr/bin/env python3
"""A UDP NAT of the strict kind on 127.0.0.1, for platform-check.sh: a port of its own for each client, and only the
server it sends to may answer there (what comes from another address is dropped, so libnpf's filtering test waits as
behind a home router). From SIGUSR1 on it carries KBPS each way, a queue of 300 ms.
Usage: nat.py LISTEN SERVER_PORT ONE_WAY_MS [KBPS]"""
import heapq
import select
import signal
import socket
import sys
import time

CLIENTS_MAX = 64     # (a client past it is not answered)
QUEUE_MAX = 20000    # packets on their way; past it dropped
QUEUE_S = 0.3        # with a rate, what waits for its turn; past it dropped


def udp(port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setblocking(False)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 2 << 20)
    s.bind(("127.0.0.1", port))
    return s


def main():
    listen, server, delay = int(sys.argv[1]), int(sys.argv[2]), float(sys.argv[3]) / 1000
    kbps, narrow = float(sys.argv[4]) if len(sys.argv) > 4 else 0, []
    signal.signal(signal.SIGUSR1, lambda *_: narrow.append(1))
    free = {True: 0.0, False: 0.0}   # (each way: when what was sent before has gone)
    front = udp(listen)
    out = {}      # client's address -> its socket
    client = {}   # that socket -> the client's address
    queue, n = [], 0
    while True:
        wait = max(0, queue[0][0] - time.monotonic()) if queue else 1
        for s in select.select([front, *client], [], [], wait)[0]:
            for _ in range(64):
                try:
                    data, frm = s.recvfrom(65536)
                except OSError:   # (nothing more, or the other end's port closed)
                    break
                n += 1
                if len(queue) >= QUEUE_MAX:
                    continue
                now = time.monotonic()
                if kbps and narrow:
                    now = max(free[s is front], now)
                    if now - time.monotonic() > QUEUE_S:
                        continue
                    now += len(data) * 8 / (kbps * 1000)
                    free[s is front] = now
                at = now + delay
                if s is front:
                    if frm not in out:
                        if len(out) >= CLIENTS_MAX:
                            continue
                        out[frm] = udp(0)
                        client[out[frm]] = frm
                    heapq.heappush(queue, (at, n, out[frm], data, ("127.0.0.1", server)))
                elif frm[1] == server:
                    heapq.heappush(queue, (at, n, front, data, client[s]))
        now = time.monotonic()
        while queue and queue[0][0] <= now:
            _, _, s, data, to = heapq.heappop(queue)
            try:
                s.sendto(data, to)
            except OSError:
                pass


main()
