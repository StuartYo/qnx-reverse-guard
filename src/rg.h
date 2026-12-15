/* qnx-reverse-guard: shared definitions.
 *
 * One binary, several roles (see docs/architecture.md):
 *   rguard bench ...     measurement harness (gear signal + latency/drop meter)
 *   rguard supervise     watchdog: spawns and restarts the roles below
 *   rguard camsim        camera source  -- SIMULATED DATA, synthetic frames
 *   rguard rvc           rear-view compositor (the protected path)
 *   rguard disp          display "driver" simulator (vsync scan-out)
 *   rguard ivi           infotainment load + fault injector
 *
 * Portable POSIX C99 + GCC __atomic builtins. Builds with gcc on Linux,
 * qcc on QNX SDP 8.0, and gcc on MSYS2/Cygwin (compile/smoke only).
 */
#ifndef RG_RG_H_INCLUDED
#define RG_RG_H_INCLUDED

#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <sys/types.h>

#define RG_SHM_NAME "/rguard_shm"
#define RG_MQ_NAME  "/rguard_hmi"
#define RG_MAGIC    0x52475244u /* "RGRD" */
#define RG_VERSION  1u

#define RG_W 160
#define RG_H 120
#define RG_RING 8
#define RG_MQ_MAXMSG 10      /* Linux default fs.mqueue.msg_max is 10 */
#define RG_MQ_MSGSIZE 128
#define RG_HMI_DRAIN_PER_TICK 8
#define RG_RVC_POLL_NS 2000000L       /* 2 ms; QNX-native build will use pulses */
#define RG_IVI_POLL_NS 10000000L      /* 10 ms */
#define RG_INFLIGHT_ALLOW 1           /* frames allowed in flight at end of hold */
#define RG_FIRST_FRAME_TIMEOUT_MS 4000

/* Priorities, expressed for SCHED_FIFO (valid on Linux 1..99, QNX 1..255). */
#define RG_PRIO_BENCH 63
#define RG_PRIO_SUP   62
#define RG_PRIO_CAM   60
#define RG_PRIO_DISP  58
#define RG_PRIO_RVC   55
#define RG_PRIO_IVI_HI 57             /* F3b: misconfigured IVI threads above rvc */

/* Fault bits (bench -> ivi via shared memory; DISPKILL is done by bench). */
enum {
    RG_F_CRASH    = 1u << 0,
    RG_F_MEM      = 1u << 1,
    RG_F_CPU      = 1u << 2,
    RG_F_CPU_HI   = 1u << 3,
    RG_F_MQFLOOD  = 1u << 4,
    RG_F_DISPKILL = 1u << 5
};

enum { RG_ROLE_CAM = 0, RG_ROLE_RVC, RG_ROLE_DISP, RG_ROLE_IVI, RG_NROLES };

struct rg_frame {
    uint64_t seq;
    int64_t  ts_ns;
    uint32_t sum;
    uint8_t  px[RG_W * RG_H];
};

struct rg_shm {
    uint32_t magic, version;

    /* control (written by bench) */
    uint32_t stop;
    uint32_t reverse;          /* gear selector in reverse: 0/1 */
    uint32_t epoch;            /* increments every backing event */
    int64_t  reverse_ts_ns;
    uint32_t fault_mask;
    uint32_t mem_cap_mb;
    uint32_t storm_threads;

    /* camera ring (written by camsim) -- SIMULATED DATA */
    uint64_t cam_seq;
    struct rg_frame cam[RG_RING];

    /* compositor output: (epoch << 40) | cam_seq, single atomic word */
    uint64_t out_word;

    /* display statistics for the current epoch (written by disp; kept in
     * shared memory so they survive a display-driver restart) */
    uint32_t st_epoch;
    int64_t  st_first_ts_ns;
    uint64_t st_first_seq;
    uint64_t st_prev_seq;
    uint32_t st_distinct;
    int64_t  st_last_change_ns;
    int64_t  st_max_gap_ns;

    /* supervision */
    pid_t    pid[RG_NROLES];
    int64_t  hb_ns[RG_NROLES];
    uint32_t restarts[RG_NROLES];
    pid_t    pid_sup;

    /* counters */
    uint64_t hmi_sent, hmi_drained;
    /* QNX-native evidence counters (plat_qnx.c); stay 0 in the portable build */
    uint64_t frame_pulses, frame_timeouts;
    uint64_t ivi_mem_mb;
};

#define RG_OUT_EPOCH(w) ((uint32_t)((w) >> 40))
#define RG_OUT_SEQ(w)   ((w) & ((1ull << 40) - 1))
#define RG_OUT_PACK(e, s) (((uint64_t)(e) << 40) | ((uint64_t)(s) & ((1ull << 40) - 1)))

#define LD(p)      __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define ST(p, v)   __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#define INC(p)     __atomic_add_fetch((p), 1, __ATOMIC_ACQ_REL)

/* common.c */
int64_t rg_now_ns(void);
void    rg_sleep_ns(int64_t ns);
void    rg_sleep_until(int64_t abs_ns);
struct rg_shm *rg_shm_open(int create);
int     rg_set_rt(int prio);      /* 0 ok, -1 not permitted (best effort) */
void    rg_set_normal(void);
void    rg_lock_memory(void);
uint32_t rg_sum(const uint8_t *p, unsigned n);
void    rg_log(const char *role, const char *fmt, ...);
const char *rg_self_path(void);
void    rg_set_self_path(const char *argv0);

/* roles */
int rg_camsim(void);
int rg_rvc(void);
int rg_disp(void);
int rg_ivi(void);
int rg_supervise(void);
int rg_bench(int argc, char **argv);

#endif
