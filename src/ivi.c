/* ivi: infotainment load generator and fault injector.
 * Reads the fault bits that bench writes into shared memory and acts them out:
 *   RG_F_CRASH    abort() immediately (supervisor restarts us -> crash loop)
 *   RG_F_MEM      allocate and touch memory until malloc fails or the cap
 *   RG_F_CPU      2 x ncpu spinning threads at normal priority
 *   RG_F_CPU_HI   same, but SCHED_FIFO above the compositor (misconfiguration)
 *   RG_F_MQFLOOD  flood the HMI message queue the compositor drains
 */
#include "rg.h"

#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

#define MEM_CHUNK (16u * 1024u * 1024u)
#define MAX_CHUNKS 4096
#define MAX_STORM 256

static struct rg_shm *S;
static volatile int g_storm_run, g_flood_run;
static pthread_t g_storm[MAX_STORM];
static int g_nstorm;
static pthread_t g_flood;
static int g_flood_on;
static void *g_chunks[MAX_CHUNKS];
static int g_nchunks;

static void *storm_main(void *arg)
{
    volatile uint64_t x = 0;
    if (arg)
        rg_set_rt(RG_PRIO_IVI_HI);
    /* Check the shared fault bits directly: with RT storm threads on every
     * CPU, our own main thread may never run again to tell us to stop. */
    while (g_storm_run && (LD(&S->fault_mask) & (RG_F_CPU | RG_F_CPU_HI)))
        x++;
    return NULL;
}

static void storm_start(int hi)
{
    int i, n = (int)LD(&S->storm_threads);
    if (n <= 0) {
        long c = sysconf(_SC_NPROCESSORS_ONLN);
        n = (int)(c > 0 ? 2 * c : 4);
    }
    if (n > MAX_STORM)
        n = MAX_STORM;
    g_storm_run = 1;
    for (i = 0; i < n; i++)
        if (pthread_create(&g_storm[g_nstorm], NULL, storm_main, hi ? (void *)1 : NULL) == 0)
            g_nstorm++;
}

static void storm_stop(void)
{
    int i;
    g_storm_run = 0;
    for (i = 0; i < g_nstorm; i++)
        pthread_join(g_storm[i], NULL);
    g_nstorm = 0;
}

static void mem_grab(void)
{
    uint32_t cap = LD(&S->mem_cap_mb);
    while (g_nchunks < MAX_CHUNKS) {
        void *p;
        if (cap && (uint64_t)(g_nchunks + 1) * (MEM_CHUNK >> 20) > cap)
            break;
        p = malloc(MEM_CHUNK);
        if (!p)
            break;
        memset(p, 0xA5, MEM_CHUNK);            /* touch every page */
        g_chunks[g_nchunks++] = p;
        ST(&S->ivi_mem_mb, (uint64_t)g_nchunks * (MEM_CHUNK >> 20));
        if (!(LD(&S->fault_mask) & RG_F_MEM))
            break;
    }
}

static void mem_release(void)
{
    while (g_nchunks > 0)
        free(g_chunks[--g_nchunks]);
    ST(&S->ivi_mem_mb, 0);
}

static void *flood_main(void *arg)
{
    mqd_t mq = mq_open(RG_MQ_NAME, O_WRONLY | O_NONBLOCK);
    char msg[RG_MQ_MSGSIZE];
    (void)arg;
    if (mq == (mqd_t)-1) {
        rg_log("ivi", "mq_open: %s (flood disabled)", strerror(errno));
        return NULL;
    }
    memset(msg, 'H', sizeof(msg));
    while (g_flood_run)
        if (mq_send(mq, msg, sizeof(msg), 0) == 0)
            INC(&S->hmi_sent);
    mq_close(mq);
    return NULL;
}

int rg_ivi(void)
{
    struct rlimit nocore = {0, 0};
    uint32_t cur = 0;
    S = rg_shm_open(0);
    if (!S)
        return 1;
    setrlimit(RLIMIT_CORE, &nocore);       /* crash loop must not fill the disk */

    while (!LD(&S->stop)) {
        uint32_t want = LD(&S->fault_mask);

        if (want & RG_F_CRASH)
            abort();

        if ((want & RG_F_MEM) && !(cur & RG_F_MEM))
            cur |= RG_F_MEM;
        if (cur & RG_F_MEM) {
            if (want & RG_F_MEM)
                mem_grab();
            else {
                mem_release();
                cur &= ~(uint32_t)RG_F_MEM;
            }
        }

        if ((want & (RG_F_CPU | RG_F_CPU_HI)) && !(cur & (RG_F_CPU | RG_F_CPU_HI))) {
            storm_start((want & RG_F_CPU_HI) != 0);
            cur |= want & (RG_F_CPU | RG_F_CPU_HI);
        } else if (!(want & (RG_F_CPU | RG_F_CPU_HI)) && (cur & (RG_F_CPU | RG_F_CPU_HI))) {
            storm_stop();
            cur &= ~(uint32_t)(RG_F_CPU | RG_F_CPU_HI);
        }

        if ((want & RG_F_MQFLOOD) && !g_flood_on) {
            g_flood_run = 1;
            g_flood_on = pthread_create(&g_flood, NULL, flood_main, NULL) == 0;
        } else if (!(want & RG_F_MQFLOOD) && g_flood_on) {
            g_flood_run = 0;
            pthread_join(g_flood, NULL);
            g_flood_on = 0;
        }

        ST(&S->hb_ns[RG_ROLE_IVI], rg_now_ns());
        rg_sleep_ns(RG_IVI_POLL_NS);
    }
    storm_stop();
    mem_release();
    return 0;
}
