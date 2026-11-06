/* supervise: portable watchdog. Spawns camsim, rvc, disp, ivi and restarts
 * any of them the moment it exits. On QNX this role is replaced by HAM
 * (High Availability Manager); on the Linux baseline by systemd
 * (Restart=always, WatchdogSec=). This fallback keeps the skeleton runnable
 * everywhere and gives both platforms the same restart policy for A/B runs. */
#include "rg.h"
#include "plat.h"

#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static const char *ROLE_ARG[RG_NROLES] = {"camsim", "rvc", "disp", "ivi"};

static pid_t spawn_role(int role)
{
    pid_t pid = fork();
    if (pid == 0) {
        char *argv[3];
        argv[0] = (char *)rg_self_path();
        argv[1] = (char *)ROLE_ARG[role];
        argv[2] = NULL;
        rg_set_normal();                    /* RT roles raise their own */
        rg_plat_role_setup(role);           /* Linux cgroup/oom, QNX APS */
        execv(argv[0], argv);
        _exit(127);
    }
    return pid;
}

int rg_supervise(void)
{
    struct rg_shm *s = rg_shm_open(0);
    int r;
    if (!s)
        return 1;
    if (rg_set_rt(RG_PRIO_SUP) != 0)
        rg_log("supervise", "SCHED_FIFO not permitted; running best effort");
    ST(&s->pid_sup, getpid());

    for (r = 0; r < RG_NROLES; r++)
        ST(&s->pid[r], spawn_role(r));

    for (;;) {
        int st;
        pid_t dead = waitpid(-1, &st, 0);
        if (dead < 0) {
            if (errno == EINTR)
                continue;
            break;                              /* ECHILD: all children gone */
        }
        if (LD(&s->stop))
            continue;                           /* draining at shutdown */
        for (r = 0; r < RG_NROLES; r++)
            if (LD(&s->pid[r]) == dead) {
                ST(&s->pid[r], spawn_role(r));
                INC(&s->restarts[r]);
                break;
            }
    }
    return 0;
}
