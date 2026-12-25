/* A UDP forwarder that impairs the path, for tests on one machine (from the P0 spike, ycode branch ycode/desk-p0):
 *   viewer -> 127.0.0.1:listen -> (loss, delay, jitter, stalls, a bottleneck rate with a router's queue) -> 127.0.0.1:to_port
 * and back. One viewer (the first address that sends). --lan: listens on every address, for a viewer on another machine;
 * --to-ip: to a host there. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif
#include "lab.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define poll WSAPoll
#define MSG_DONTWAIT 0            /* (no_wait instead) */
typedef SOCKET sock;
static void no_wait(sock s) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock;
static void no_wait(sock s) { (void)s; }
#endif

#define NQ 8192                   /* datagrams held per direction; full: dropped (counted) */
#define QBYTES (384 * 1024)       /* the bottleneck's queue in bytes (a home router's); past it: tail drop */
#define PMAX 1500

typedef struct pkt { uint64_t at; int len; uint8_t d[PMAX]; } pkt;
typedef struct dirq {
    pkt *q;
    int h, n;
    int bytes;
    uint64_t link_free;           /* when the bottleneck finishes the last packet put on it */
    uint64_t in, out, lost, tail;
    uint64_t bytes_out;           /* the datagrams' bytes passed on (UDP payload: the wire, less IP and UDP headers) */
    uint64_t stall_next, stall_until;
} dirq;

static double frand(void) { return (double)rand() / RAND_MAX; }

static volatile sig_atomic_t stop_now;   /* SIGTERM: the last line printed, then out (run.sh's kill) */
static void on_term(int sig) { (void)sig; stop_now = 1; }

static uint64_t t_start_us;   /* (the outage's and the steps' clock: from the first packet, so that a host slow to start
                                * does not put the connecting itself into the outage) */


static void enq(dirq *d, const lab_opts *o, const uint8_t *b, int len) {
    d->in++;
    if (!t_start_us) {
        t_start_us = yr_now_us();
        if (o->outage_for > 0) fprintf(stderr, "netem: the network goes at %.2f\n", (double)t_start_us / 1e6 + o->outage_at);
    }
    if (o->outage_for > 0) {   /* (the network gone: nothing passes, both ways) */
        double t = (double)(yr_now_us() - t_start_us) / 1e6;
        if (t >= o->outage_at && t < o->outage_at + o->outage_for) { d->lost++; return; }
    }
    if (frand() * 100 < o->loss) { d->lost++; return; }
    if (d->n == NQ || d->bytes + len > QBYTES) { d->tail++; return; }
    uint64_t now = (yr_now_us() * 1000);
    /* the bottleneck: one packet at a time at rate; then the propagation delay and jitter */
    uint64_t start = d->link_free > now ? d->link_free : now;
    double rate = lab_rate_at(o, (double)(yr_now_us() - t_start_us) / 1e6);
    uint64_t tx = rate > 0 ? (uint64_t)(len * 8 / (rate * 1e6) * 1e9) : 0;
    d->link_free = start + tx;
    double j = o->jitter_ms > 0 ? (frand() * 2 - 1) * o->jitter_ms : 0;
    if (o->stall_every > 0) {   /* (each way by itself; what comes meanwhile goes on when it is over: none is lost) */
        uint64_t t = yr_now_us();
        if (t >= d->stall_next) {
            d->stall_until = t + (uint64_t)(frand() * o->stall_max * 1000);
            d->stall_next = t + (uint64_t)((0.5 + frand()) * o->stall_every * 1000);
        }
        if (t < d->stall_until) j += (double)(d->stall_until - t) / 1000.0;
    }
    double delay = o->delay_ms + j;
    if (delay < 0) delay = 0;
    pkt *p = &d->q[(d->h + d->n) % NQ];
    p->at = d->link_free + (uint64_t)(delay * 1e6);
    /* (FIFO: a packet never leaves before the one ahead of it) */
    if (d->n) { pkt *prev = &d->q[(d->h + d->n - 1) % NQ]; if (p->at < prev->at) p->at = prev->at; }
    p->len = len;
    memcpy(p->d, b, (size_t)len);
    d->n++;
    d->bytes += len;
}

static void flush(dirq *d, sock fd, const struct sockaddr_in *to) {
    uint64_t now = (yr_now_us() * 1000);
    while (d->n && d->q[d->h].at <= now) {
        pkt *p = &d->q[d->h];
        sendto(fd, (const char *)p->d, p->len, 0, (const struct sockaddr *)to, sizeof *to);
        d->bytes -= p->len;
        d->bytes_out += (uint64_t)p->len;
        d->h = (d->h + 1) % NQ;
        d->n--;
        d->out++;
    }
}

int lab_netem(const lab_opts *o) {
#ifdef _WIN32
    WSADATA wd;
    WSAStartup(MAKEWORD(2, 2), &wd);
#endif
    sock lfd = socket(AF_INET, SOCK_DGRAM, 0), ufd = socket(AF_INET, SOCK_DGRAM, 0);
    no_wait(lfd);
    no_wait(ufd);
    struct sockaddr_in la = { .sin_family = AF_INET, .sin_port = htons((uint16_t)o->listen) };
    la.sin_addr.s_addr = htonl(o->lan ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(lfd, (struct sockaddr *)&la, sizeof la)) { perror("netem: bind"); return 2; }
    struct sockaddr_in host = { .sin_family = AF_INET, .sin_port = htons((uint16_t)o->to_port) };
    host.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (o->to_ip && inet_pton(AF_INET, o->to_ip, &host.sin_addr) != 1) { fprintf(stderr, "netem: --to-ip %s?\n", o->to_ip); return 2; }
    int big = 4 << 20;
    setsockopt(lfd, SOL_SOCKET, SO_RCVBUF, (const char *)&big, sizeof big);
    setsockopt(ufd, SOL_SOCKET, SO_RCVBUF, (const char *)&big, sizeof big);
    setsockopt(lfd, SOL_SOCKET, SO_SNDBUF, (const char *)&big, sizeof big);
    setsockopt(ufd, SOL_SOCKET, SO_SNDBUF, (const char *)&big, sizeof big);
    struct sockaddr_in client;
    bool have_client = false;
    dirq up = { 0 }, down = { 0 };
    up.q = malloc(sizeof(pkt) * NQ);
    down.q = malloc(sizeof(pkt) * NQ);
    if (!up.q || !down.q) abort();
    if (o->seed) srand((unsigned)o->seed);
    fprintf(stderr, "netem: udp %d -> %d, loss %.1f%%, delay %.0f±%.0f ms, rate %.1f Mbit/s\n", o->listen, o->to_port, o->loss,
            o->delay_ms, o->jitter_ms, o->rate_mbit);
    if (o->stall_every > 0) fprintf(stderr, "netem: every %.0f ms or so still for up to %.0f ms\n", o->stall_every, o->stall_max);
    for (int i = 0; i < o->nsteps; i++) fprintf(stderr, "netem: at %.1f s: rate %.1f Mbit/s\n", o->step_at[i], o->step_rate[i]);
    uint64_t last = (yr_now_us() * 1000);
    uint8_t b[2048];
    signal(SIGTERM, on_term);
    for (;;) {
        struct pollfd pf[2] = { { lfd, POLLIN, 0 }, { ufd, POLLIN, 0 } };
        poll(pf, 2, 1);
        if (pf[0].revents & POLLIN) {
            struct sockaddr_in from;
            socklen_t fl = sizeof from;
            int n;
            while ((n = (int)recvfrom(lfd, (char *)b, sizeof b, MSG_DONTWAIT, (struct sockaddr *)&from, &fl)) > 0) {
                client = from;   /* (the newest client: a viewer started again comes from a new port) */
                have_client = true;
                if (n <= PMAX) enq(&up, o, b, n);
                fl = sizeof from;
            }
        }
        if (pf[1].revents & POLLIN) {
            int n;
            while ((n = (int)recv(ufd, (char *)b, sizeof b, MSG_DONTWAIT)) > 0)
                if (n <= PMAX) enq(&down, o, b, n);
        }
        flush(&up, ufd, &host);
        if (have_client) flush(&down, lfd, &client);
        uint64_t now = (yr_now_us() * 1000);
        if (now - last > 1000000000ull || stop_now) {
            fprintf(stderr, "netem: down in %llu out %llu lost %llu tail %llu queued %d B, %llu bytes out | up in %llu lost %llu "
                    "tail %llu, %llu bytes out\n",
                    (unsigned long long)down.in, (unsigned long long)down.out, (unsigned long long)down.lost,
                    (unsigned long long)down.tail, down.bytes, (unsigned long long)down.bytes_out, (unsigned long long)up.in,
                    (unsigned long long)up.lost, (unsigned long long)up.tail, (unsigned long long)up.bytes_out);
            last = now;
            if (stop_now) return 0;
        }
    }
}
