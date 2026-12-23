"""The programs at both ends of a forwarded port, for fwd-check.sh:
  serve PORT                  on 127.0.0.1: the first line says what for: "echo", "send N" (N bytes of a known pattern)
  measure PORT MB [CONNS]     through the port: an echo's way there and back, alone; the same while MB are fetched (each of
                              CONNS connections its share) and another connection asks for as much and never reads; the
                              bytes compared
"""
import socket, sys, threading, time

BLOCK = bytes((i * 7 + (i >> 8)) & 255 for i in range(1 << 16))


def conn(port, line):
    s = socket.create_connection(("127.0.0.1", port), 20)
    s.settimeout(120)
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    s.sendall(line.encode() + b"\n")
    return s


def handle(s):
    try:
        s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        f = s.makefile("rb", buffering=0)
        what = b""
        while not what.endswith(b"\n"):
            b = f.read(1)
            if not b:
                return
            what += b
        w = what.decode().split()
        if w[0] == "send":
            n = int(w[1])
            while n > 0:
                s.sendall(BLOCK[:n])
                n -= len(BLOCK)
        else:
            while True:
                b = s.recv(65536)
                if not b:
                    break
                s.sendall(b)
    except OSError:
        pass
    finally:
        s.close()


def serve(port):
    l = socket.socket()
    l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    l.bind(("127.0.0.1", port))
    l.listen(64)
    while True:
        s, _ = l.accept()
        threading.Thread(target=handle, args=(s,), daemon=True).start()


def fetch(port, n, out):
    s = conn(port, "send %d" % n)
    at, good = 0, True
    while at < n:
        b = s.recv(1 << 18)
        if not b:
            break
        k = at % len(BLOCK)
        want = (BLOCK * (2 + (k + len(b)) // len(BLOCK)))[k:k + len(b)]
        good &= b == want
        at += len(b)
    out.append(at if good else -1)


def echoes(s, until):
    ms = []
    while not until():
        t = time.time()
        s.sendall(b"x" * 20)
        n = 0
        while n < 20:
            b = s.recv(64)
            if not b:
                raise SystemExit("the echo's connection ended")
            n += len(b)
        ms.append((time.time() - t) * 1000)
        time.sleep(0.02)
    ms.sort()
    return ms


def measure(port, mb, conns):
    s = conn(port, "echo")
    t = time.time()
    a = echoes(s, lambda: time.time() - t > 4)
    stuck = conn(port, "send %d" % (mb << 20))
    out, t, share = [], time.time(), (mb << 20) // conns
    th = [threading.Thread(target=fetch, args=(port, share, out)) for _ in range(conns)]
    for x in th:
        x.start()
    b = echoes(s, lambda: not any(x.is_alive() for x in th))
    secs = time.time() - t
    stuck.close()
    ok = out == [share] * conns
    print("echo alone p50 %.1f p95 %.1f ms, beside p50 %.1f p95 %.1f ms; %d MB in %.1f s, %.2f MB/s, %s" %
          (a[len(a) // 2], a[int(len(a) * .95)], b[len(b) // 2], b[int(len(b) * .95)], mb, secs, mb / secs, "the same bytes" if ok else "NOT the same: %s" % out))
    raise SystemExit(0 if ok else 1)


if sys.argv[1] == "serve":
    serve(int(sys.argv[2]))
else:
    measure(int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]) if len(sys.argv) > 4 else 1)
