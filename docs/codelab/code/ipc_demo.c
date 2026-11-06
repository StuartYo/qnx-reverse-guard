/* ipc_demo.c -- companion program for the codelab
 * "Pulses and priority inheritance on QNX 8.0, measured in QEMU".
 *
 * One process, three parts:
 *   server thread  name_attach("ipc_demo"), MsgReceive() loop
 *   part 1         a client thread sends 1000 pulses whose 64-bit value is
 *                  the send time; the server prints wake-up latency p50/p99/max
 *   part 2         two client threads at priority 10 and 40 send a message;
 *                  the server prints the priority it is running at while it
 *                  handles each one (QNX message passing: the receiver runs at
 *                  the sender's priority)
 *
 * Build:  qcc -Vgcc_ntox86_64 -o ipc_demo ipc_demo.c
 * STATUS 2026-11-07: draft, NOT YET COMPILED OR RUN on QNX 8.0.
 */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

#define NAME "ipc_demo"
#define CODE_STAMP (_PULSE_CODE_MINAVAIL + 1)
#define N_PULSES 1000

union msg {
    struct _pulse pulse;
    uint16_t type;
    struct { uint16_t type; int sender_prio; } req;
};

static name_attach_t *att;
static int64_t lat_ns[N_PULSES];
static volatile int n_lat;

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static int my_prio(void)
{
    struct sched_param sp;
    int policy;
    pthread_getschedparam(pthread_self(), &policy, &sp);
    return sp.sched_priority;
}

static void set_prio(int prio)
{
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = prio;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
}

static void *server(void *arg)
{
    union msg m;
    (void)arg;
    for (;;) {
        rcvid_t rcvid = MsgReceive(att->chid, &m, sizeof(m), NULL);
        if (rcvid == -1)
            continue;
        if (rcvid == 0) {                                  /* a pulse */
            if (m.pulse.code == CODE_STAMP && n_lat < N_PULSES)
                lat_ns[n_lat++] = now_ns() - (int64_t)m.pulse.value.sival_long;
            else if (m.pulse.code == _PULSE_CODE_DISCONNECT)
                ConnectDetach(m.pulse.scoid);
            continue;
        }
        if (m.type == _IO_CONNECT) {                       /* from name_open() */
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (m.type > _IO_BASE && m.type <= _IO_MAX) {
            MsgError(rcvid, ENOSYS);
            continue;
        }
        printf("  request from a priority-%d client, server thread runs at %d\n",
               m.req.sender_prio, my_prio());
        MsgReply(rcvid, EOK, NULL, 0);
    }
    return NULL;
}

static int cmp(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

static void *pulser(void *arg)
{
    int coid = name_open(NAME, 0), i;
    (void)arg;
    set_prio(20);
    for (i = 0; i < N_PULSES; i++) {
        MsgSendPulse(coid, -1, CODE_STAMP, (long)now_ns());
        usleep(1000);
    }
    name_close(coid);
    return NULL;
}

static void *requester(void *arg)
{
    int prio = (int)(intptr_t)arg;
    int coid = name_open(NAME, 0);
    union msg m;
    set_prio(prio);
    memset(&m, 0, sizeof(m));
    m.req.type = _IO_MAX + 1;                              /* our own message type */
    m.req.sender_prio = prio;
    MsgSend(coid, &m, sizeof(m.req), NULL, 0);
    name_close(coid);
    return NULL;
}

int main(void)
{
    pthread_t s, c;
    att = name_attach(NULL, NAME, 0);
    if (!att) {
        perror("name_attach");
        return 1;
    }
    pthread_create(&s, NULL, server, NULL);

    puts("part 1: pulse wake-up latency (1000 pulses, sender at priority 20)");
    pthread_create(&c, NULL, pulser, NULL);
    pthread_join(c, NULL);
    usleep(10000);
    qsort(lat_ns, (size_t)n_lat, sizeof(lat_ns[0]), cmp);
    if (n_lat > 0)
        printf("  %d pulses: p50 %.1f us, p99 %.1f us, max %.1f us\n", n_lat,
               lat_ns[n_lat / 2] / 1e3, lat_ns[(n_lat * 99) / 100] / 1e3,
               lat_ns[n_lat - 1] / 1e3);

    puts("part 2: priority inheritance on MsgSend");
    pthread_create(&c, NULL, requester, (void *)(intptr_t)10);
    pthread_join(c, NULL);
    pthread_create(&c, NULL, requester, (void *)(intptr_t)40);
    pthread_join(c, NULL);
    return 0;
}
