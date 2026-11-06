/* plat: the only place where the build differs between operating systems.
 *
 * Portable build (Linux, MSYS2/Cygwin, and QNX for the A/B "portable" run):
 *   src/plat_posix.c  -- shared-memory polling + POSIX message queue
 * QNX-native build (make TARGET=qnx PLAT=qnx):
 *   src/plat_qnx.c    -- frame-ready pulses, synchronous message passing with
 *                        priority inheritance, (later) /dev/cam0 resource manager
 *
 * The roles (src/roles.c, src/ivi.c, src/bench.c, src/supervise.c) only call
 * these functions, so one measured difference between two runs maps to one
 * swapped mechanism. Search for "QNX-VERIFY" to find every point that still
 * has to be checked on a QNX 8.0 target.
 */
#ifndef RG_PLAT_H
#define RG_PLAT_H

#include <stddef.h>
#include <stdint.h>
#include "rg.h"

/* Name of the implementation, written into results.json. */
const char *rg_plat_name(void);

/* ---- camera -> compositor: "a new frame is ready" ---------------------- */
/* rvc: set up whatever the notifier needs. 0 ok, -1 error (rvc then polls). */
int  rg_plat_frame_server_init(struct rg_shm *s);
/* camsim: called after every frame is published. Never blocks. */
void rg_plat_frame_notify(struct rg_shm *s, uint64_t seq);
/* rvc: wait until a frame notification or until abs_deadline_ns
 * (CLOCK_MONOTONIC). Returns 1 if woken by a notification, 0 on timeout. */
int  rg_plat_frame_wait(struct rg_shm *s, int64_t abs_deadline_ns);

/* ---- infotainment -> compositor: HMI requests -------------------------- */
/* bench: create the channel before any role starts. 0 ok, -1 unavailable. */
int  rg_plat_hmi_create(void);
void rg_plat_hmi_destroy(void);
/* rvc: open the server end. */
int  rg_plat_hmi_server_open(struct rg_shm *s);
/* rvc frame loop: handle at most `max` pending requests; returns how many.
 * (QNX-native: requests are served by a separate thread that runs at the
 * sender's priority, so this returns 0 and costs nothing.) */
int  rg_plat_hmi_drain(struct rg_shm *s, int max);
/* ivi: client end. send returns 0 when the request was delivered. */
int  rg_plat_hmi_client_open(void);
int  rg_plat_hmi_send(const void *msg, size_t len);
void rg_plat_hmi_client_close(void);

/* ---- per-role process setup (supervise, in the child before exec) ------ */
/* Linux baseline: cgroup v2 placement for ivi and oom_score_adj for the
 * protected roles, both driven by environment variables (see
 * baseline/linux/README.md). QNX: adaptive-partition placement (TODO). */
void rg_plat_role_setup(int role);

#endif
