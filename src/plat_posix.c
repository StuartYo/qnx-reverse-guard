/* Portable implementation of src/plat.h: POSIX only.
 * Used on Linux (baseline), MSYS2/Cygwin (compile + smoke) and on QNX for
 * the "portable" A/B run that the QNX-native build is compared against. */
#include "plat.h"

#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

const char *rg_plat_name(void)
{
    return "posix";
}

/* Frame notification: none. The compositor polls shared memory every
 * RG_RVC_POLL_NS, which is what a typical Linux userspace compositor without
 * a dedicated eventfd path would do. */
int rg_plat_frame_server_init(struct rg_shm *s)
{
    (void)s;
    return 0;
}

void rg_plat_frame_notify(struct rg_shm *s, uint64_t seq)
{
    (void)s;
    (void)seq;
}

int rg_plat_frame_wait(struct rg_shm *s, int64_t abs_deadline_ns)
{
    (void)s;
    rg_sleep_until(abs_deadline_ns);
    return 0;
}

/* HMI: POSIX message queue, drained with a fixed bound per compositor tick. */
static mqd_t g_srv = (mqd_t)-1, g_cli = (mqd_t)-1;

int rg_plat_hmi_create(void)
{
    struct mq_attr ma;
    mqd_t mq;
    mq_unlink(RG_MQ_NAME);
    memset(&ma, 0, sizeof(ma));
    ma.mq_maxmsg = RG_MQ_MAXMSG;
    ma.mq_msgsize = RG_MQ_MSGSIZE;
    mq = mq_open(RG_MQ_NAME, O_RDWR | O_CREAT | O_EXCL, 0600, &ma);
    if (mq == (mqd_t)-1) {
        rg_log("plat", "mq_open: %s (HMI channel unavailable)", strerror(errno));
        return -1;
    }
    mq_close(mq);
    return 0;
}

void rg_plat_hmi_destroy(void)
{
    mq_unlink(RG_MQ_NAME);
}

int rg_plat_hmi_server_open(struct rg_shm *s)
{
    (void)s;
    g_srv = mq_open(RG_MQ_NAME, O_RDONLY | O_NONBLOCK);
    if (g_srv == (mqd_t)-1) {
        rg_log("rvc", "mq_open: %s (HMI queue disabled)", strerror(errno));
        return -1;
    }
    return 0;
}

int rg_plat_hmi_drain(struct rg_shm *s, int max)
{
    char msg[RG_MQ_MSGSIZE];
    int i;
    if (g_srv == (mqd_t)-1)
        return 0;
    for (i = 0; i < max; i++) {
        if (mq_receive(g_srv, msg, sizeof(msg), NULL) < 0)
            break;
        INC(&s->hmi_drained);
    }
    return i;
}

int rg_plat_hmi_client_open(void)
{
    g_cli = mq_open(RG_MQ_NAME, O_WRONLY | O_NONBLOCK);
    if (g_cli == (mqd_t)-1) {
        rg_log("ivi", "mq_open: %s (flood disabled)", strerror(errno));
        return -1;
    }
    return 0;
}

int rg_plat_hmi_send(const void *msg, size_t len)
{
    if (g_cli == (mqd_t)-1)
        return -1;
    return mq_send(g_cli, (const char *)msg, len, 0) == 0 ? 0 : -1;
}

void rg_plat_hmi_client_close(void)
{
    if (g_cli != (mqd_t)-1)
        mq_close(g_cli);
    g_cli = (mqd_t)-1;
}

/* Linux baseline hardening, the way a careful engineer would set it up.
 *   RG_IVI_CGROUP=/sys/fs/cgroup/rguard/ivi  -> ivi joins that cgroup v2
 *     (memory.max and cpu.max are set by baseline/linux/guest-setup.sh)
 *   RG_OOM_PROTECT=1 -> camsim, rvc, disp get oom_score_adj -1000
 * Both need root inside the Linux guest. Silently skipped elsewhere. */
static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    if (!f) {
        rg_log("plat", "cannot open %s: %s", path, strerror(errno));
        return;
    }
    if (fputs(text, f) < 0 || fclose(f) != 0)
        rg_log("plat", "cannot write %s", path);
}

void rg_plat_role_setup(int role)
{
#if defined(__linux__)
    const char *cg = getenv("RG_IVI_CGROUP");
    const char *oom = getenv("RG_OOM_PROTECT");
    char buf[512];
    if (role == RG_ROLE_IVI && cg && *cg) {
        snprintf(buf, sizeof(buf), "%s/cgroup.procs", cg);
        {
            char pid[32];
            snprintf(pid, sizeof(pid), "%ld\n", (long)getpid());
            write_file(buf, pid);
        }
    }
    if (role != RG_ROLE_IVI && oom && !strcmp(oom, "1"))
        write_file("/proc/self/oom_score_adj", "-1000\n");
#else
    (void)role;
    (void)write_file;
#endif
}
