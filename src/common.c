#include "rg.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static char g_self[PATH_MAX];

int64_t rg_now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

void rg_sleep_until(int64_t abs_ns)
{
    struct timespec ts;
    ts.tv_sec = (time_t)(abs_ns / 1000000000LL);
    ts.tv_nsec = (long)(abs_ns % 1000000000LL);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) == EINTR) {
    }
}

void rg_sleep_ns(int64_t ns)
{
    if (ns > 0)
        rg_sleep_until(rg_now_ns() + ns);
}

struct rg_shm *rg_shm_open(int create)
{
    int fd;
    struct rg_shm *s;

    if (create) {
        shm_unlink(RG_SHM_NAME);
        fd = shm_open(RG_SHM_NAME, O_RDWR | O_CREAT | O_EXCL, 0600);
    } else {
        fd = shm_open(RG_SHM_NAME, O_RDWR, 0600);
    }
    if (fd < 0) {
        rg_log("common", "shm_open: %s", strerror(errno));
        return NULL;
    }
    if (create && ftruncate(fd, (off_t)sizeof(struct rg_shm)) != 0) {
        rg_log("common", "ftruncate: %s", strerror(errno));
        close(fd);
        return NULL;
    }
    s = mmap(NULL, sizeof(struct rg_shm), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (s == MAP_FAILED) {
        rg_log("common", "mmap: %s", strerror(errno));
        return NULL;
    }
    if (create) {
        memset(s, 0, sizeof(*s));
        s->version = RG_VERSION;
        ST(&s->magic, RG_MAGIC);
    } else if (LD(&s->magic) != RG_MAGIC || s->version != RG_VERSION) {
        rg_log("common", "shared memory has wrong magic/version");
        munmap(s, sizeof(*s));
        return NULL;
    }
    return s;
}

int rg_set_rt(int prio)
{
    struct sched_param sp;
    int rc;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = prio;
    rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    return rc == 0 ? 0 : -1;
}

void rg_set_normal(void)
{
    /* Drop back to time-sharing priority (used before exec of non-RT roles,
     * which would otherwise inherit the supervisor's SCHED_FIFO priority). */
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
#if defined(__QNXNTO__)
    sp.sched_priority = 10;                 /* QNX default user priority */
#else
    sp.sched_priority = sched_get_priority_min(SCHED_OTHER);
#endif
    pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
}

void rg_lock_memory(void)
{
#if defined(MCL_CURRENT) && defined(MCL_FUTURE) && !defined(__CYGWIN__)
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0)
        rg_log("common", "mlockall not permitted (%s); continuing", strerror(errno));
#endif
}

uint32_t rg_sum(const uint8_t *p, unsigned n)
{
    /* FNV-1a, enough to detect torn or corrupted frames */
    uint32_t h = 2166136261u;
    unsigned i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

void rg_log(const char *role, const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "[%s %ld] ", role, (long)getpid());
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

void rg_set_self_path(const char *argv0)
{
    /* Resolve once at startup so the supervisor can re-exec us. */
    if (!realpath(argv0, g_self)) {
        strncpy(g_self, argv0, sizeof(g_self) - 1);
        g_self[sizeof(g_self) - 1] = '\0';
    }
}

const char *rg_self_path(void)
{
    return g_self;
}
