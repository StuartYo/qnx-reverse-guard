/* QNX-native implementation of src/plat.h (make TARGET=qnx PLAT=qnx).
 *
 * STATUS 2026-12-15: built with qcc (QNX SDP 8.0, -Vgcc_ntox86_64, no
 * warnings) and run on the QNX 8.0 QEMU quick start image. Each point that
 * needed a target check is now marked VERIFIED with the evidence file in
 * results/evidence/, or NOT IMPLEMENTED.
 *
 * What changes compared with plat_posix.c:
 *  1. Frame-ready: camsim sends a pulse (MsgSendPulse) to the compositor's
 *     channel instead of the compositor polling shared memory every 2 ms.
 *  2. HMI requests: synchronous MsgSend to a separate HMI thread in rvc.
 *     QNX message passing is priority-driven: the receiving thread runs at
 *     the sender's priority, so a flood from the normal-priority
 *     infotainment process is served at infotainment priority and cannot
 *     delay the compositor's frame thread (55). A sender also blocks until
 *     its request is replied to, so a flood throttles itself.
 *  3. NOT IMPLEMENTED: camera as a resource manager at /dev/cam0 (see the
 *     note at the end of this file).
 *
 * MsgReceive() returns rcvid_t in 8.0 (not int); pulses arrive with rcvid 0.
 * References (QNX SDP 8.0 library reference, qnx.com/developers/docs/8.0):
 *   name_attach(), name_open(), MsgReceive(), MsgReply(), MsgError(),
 *   MsgSend(), MsgSendPulse(), TimerTimeout(), ConnectDetach().
 */
#include "plat.h"

#if !defined(__QNXNTO__)
#error "plat_qnx.c is only for QNX builds (make TARGET=qnx PLAT=qnx)"
#endif

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

#define RG_FRAME_NAME "rguard_frame"
#define RG_HMI_NAME   "rguard_hmi"
#define RG_PULSE_FRAME (_PULSE_CODE_MINAVAIL + 1)

const char *rg_plat_name(void)
{
    return "qnx-native";
}

/* Receive buffer for a server channel created by name_attach(): it gets our
 * pulses, the _IO_CONNECT message that name_open() sends, and system pulses
 * such as _PULSE_CODE_DISCONNECT. */
union rg_qmsg {
    struct _pulse pulse;
    uint16_t type;
    char hmi[RG_MQ_MSGSIZE];
};

/* Handle the housekeeping messages every name_attach() server must answer.
 * Returns 1 if the message was consumed. */
static int housekeeping(rcvid_t rcvid, union rg_qmsg *m)
{
    if (rcvid == 0) {
        switch (m->pulse.code) {
        case _PULSE_CODE_DISCONNECT:
            ConnectDetach(m->pulse.scoid);      /* client went away */
            return 1;
        case _PULSE_CODE_UNBLOCK:
            return 1;
        default:
            return 0;
        }
    }
    if (m->type == _IO_CONNECT) {                /* from name_open() */
        MsgReply(rcvid, EOK, NULL, 0);
        return 1;
    }
    if (m->type > _IO_BASE && m->type <= _IO_MAX) {
        MsgError(rcvid, ENOSYS);
        return 1;
    }
    return 0;
}

/* ---- frame-ready pulses ------------------------------------------------- */

static name_attach_t *g_frame_att;
static int g_frame_coid = -1;
static uint64_t g_frame_retry_at;
static int g_pulse_prio;                     /* 0 = not read yet, -1 = sender's */

int rg_plat_frame_server_init(struct rg_shm *s)
{
    (void)s;
    /* VERIFIED 2026-12-15: name_attach() with NULL dispatch creates its own
     * channel and camsim reaches it with name_open() + MsgSendPulse(): the
     * bench log line "frame_pulses=N" counts pulses received here
     * (results/evidence/qnx-native-pidin-F3b.txt, results/qnx-native-qemu-dev-seed42.log). */
    g_frame_att = name_attach(NULL, RG_FRAME_NAME, 0);
    if (!g_frame_att) {
        rg_log("rvc", "name_attach(%s): %s; falling back to polling", RG_FRAME_NAME,
               strerror(errno));
        return -1;
    }
    return 0;
}

void rg_plat_frame_notify(struct rg_shm *s, uint64_t seq)
{
    (void)s;
    if (g_frame_coid < 0) {
        if (seq < g_frame_retry_at)
            return;                              /* compositor not up yet */
        g_frame_coid = name_open(RG_FRAME_NAME, 0);
        if (g_frame_coid < 0) {
            g_frame_retry_at = seq + 15;         /* retry in ~0.5 s */
            return;
        }
    }
    /* priority -1 = the calling thread's priority (60); value is a 64-bit
     * long in 8.0 (MsgSendPulse() reference).
     * Control run only: RG_PULSE_PRIO=N sends the pulse at priority N
     * instead, so the effect of the pulse priority can be separated from
     * the effect of blocking in MsgReceive (docs/results.md, Control runs).
     * Unset (the default, and every main run): -1. */
    if (g_pulse_prio == 0) {
        const char *e = getenv("RG_PULSE_PRIO");
        int v = e ? atoi(e) : 0;
        g_pulse_prio = (v >= 1 && v <= 255) ? v : -1;
        if (g_pulse_prio > 0)
            rg_log("camsim", "control run: frame pulses sent at priority %d", g_pulse_prio);
    }
    if (MsgSendPulse(g_frame_coid, g_pulse_prio, RG_PULSE_FRAME, (long)seq) == -1) {
        name_close(g_frame_coid);                /* compositor restarted */
        g_frame_coid = -1;
        g_frame_retry_at = seq + 1;
    }
}

int rg_plat_frame_wait(struct rg_shm *s, int64_t abs_deadline_ns)
{
    union rg_qmsg m;
    if (!g_frame_att) {
        rg_sleep_until(abs_deadline_ns);
        return 0;
    }
    for (;;) {
        int64_t left = abs_deadline_ns - rg_now_ns();
        uint64_t ns;
        rcvid_t rcvid;
        if (left <= 0)
            return 0;
        ns = (uint64_t)left;
        /* VERIFIED 2026-12-15: relative timeout on the receive-blocked
         * state; expiries are counted in frame_timeouts (bench log). */
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &ns, NULL);
        rcvid = MsgReceive(g_frame_att->chid, &m, sizeof(m), NULL);
        if (rcvid == -1) {
            if (errno == ETIMEDOUT)
                INC(&s->frame_timeouts);         /* TimerTimeout() fired */
            return 0;                            /* ETIMEDOUT or EINTR */
        }
        if (housekeeping(rcvid, &m))
            continue;
        if (rcvid == 0 && m.pulse.code == RG_PULSE_FRAME) {
            INC(&s->frame_pulses);
            return 1;
        }
        if (rcvid > 0)
            MsgError(rcvid, ENOSYS);             /* nobody should send here */
    }
}

/* ---- HMI requests over synchronous message passing ---------------------- */

static name_attach_t *g_hmi_att;
static int g_hmi_coid = -1;
static struct rg_shm *g_hmi_shm;

int rg_plat_hmi_create(void)
{
    return 0;                                    /* the server creates it */
}

void rg_plat_hmi_destroy(void)
{
}

static void *hmi_thread(void *arg)
{
    union rg_qmsg m;
    (void)arg;
    /* Default (time-sharing) priority. While serving a request this thread
     * runs at the sender's priority (QNX priority inheritance on receive).
     * VERIFIED 2026-12-15: pidin during F5 shows this thread (rvc tid 2) at
     * 10o RUNNING, the flooding ivi thread at 10o, the frame thread at 60f
     * (results/evidence/qnx-native-pidin-F5.txt); ipc_demo shows the server
     * thread at 10 for a priority-10 sender and at 40 for a priority-40
     * sender (results/evidence/qnx-ipc_demo.txt).
     * Side effect found on the target: the frame thread receives pulses sent
     * at camsim's priority (60), so it runs at 60, not at its own 55 (see
     * results/evidence/qnx-native-pidin-F3b.txt and docs/faults.md F3b). */
    for (;;) {
        rcvid_t rcvid = MsgReceive(g_hmi_att->chid, &m, sizeof(m), NULL);
        if (rcvid == -1)
            continue;
        if (housekeeping(rcvid, &m) || rcvid == 0)
            continue;
        INC(&g_hmi_shm->hmi_drained);
        MsgReply(rcvid, EOK, NULL, 0);
    }
    return NULL;
}

int rg_plat_hmi_server_open(struct rg_shm *s)
{
    pthread_attr_t a;
    pthread_t t;
    struct sched_param sp;
    g_hmi_shm = s;
    g_hmi_att = name_attach(NULL, RG_HMI_NAME, 0);
    if (!g_hmi_att) {
        rg_log("rvc", "name_attach(%s): %s (HMI disabled)", RG_HMI_NAME, strerror(errno));
        return -1;
    }
    pthread_attr_init(&a);
    pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&a, SCHED_OTHER);
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = 10;                      /* QNX default user priority */
    pthread_attr_setschedparam(&a, &sp);
    if (pthread_create(&t, &a, hmi_thread, NULL) != 0) {
        rg_log("rvc", "HMI thread: %s", strerror(errno));
        return -1;
    }
    pthread_detach(t);
    return 0;
}

int rg_plat_hmi_drain(struct rg_shm *s, int max)
{
    (void)s;
    (void)max;
    return 0;                                    /* served by hmi_thread */
}

int rg_plat_hmi_client_open(void)
{
    int i;
    for (i = 0; i < 50 && g_hmi_coid < 0; i++) {
        g_hmi_coid = name_open(RG_HMI_NAME, 0);
        if (g_hmi_coid < 0)
            rg_sleep_ns(10000000LL);
    }
    if (g_hmi_coid < 0) {
        rg_log("ivi", "name_open(%s): %s (flood disabled)", RG_HMI_NAME, strerror(errno));
        return -1;
    }
    return 0;
}

int rg_plat_hmi_send(const void *msg, size_t len)
{
    if (g_hmi_coid < 0)
        return -1;
    if (MsgSend(g_hmi_coid, msg, len, NULL, 0) == -1) {
        name_close(g_hmi_coid);
        g_hmi_coid = -1;
        rg_plat_hmi_client_open();
        return -1;
    }
    return 0;
}

void rg_plat_hmi_client_close(void)
{
    if (g_hmi_coid >= 0)
        name_close(g_hmi_coid);
    g_hmi_coid = -1;
}

/* ---- per-role setup ------------------------------------------------------ */

void rg_plat_role_setup(int role)
{
    (void)role;
    /* NOT IMPLEMENTED: adaptive partitioning. The QNX 8.0 QEMU quick start
     * image has no `aps` utility (checked 2026-12-15), so F3b runs with
     * priorities only on every platform. */
}

/* NOT IMPLEMENTED (idea, not measured): camera resource manager.
 * camsim registers /dev/cam0 with resmgr_attach(); rvc open()s it and
 * receives frame-ready pulses through ionotify() instead of name_open().
 * This makes the camera look like a real QNX driver (the "Best use of
 * QNX-specific technologies" criterion lists resource managers). Only do it
 * after the pulse path above is measured, so the effect of each change is
 * visible on its own.
 *
 * NOT IMPLEMENTED: HAM. The quick start image does not ship `ham`
 * (checked 2026-12-15); every run uses `rguard supervise` on all platforms. */
