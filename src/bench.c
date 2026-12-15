/* bench: measurement harness. Plays the gear selector (reverse on/off),
 * injects the fault for each scenario, and measures for every backing event:
 *   latency_ms  reverse asserted -> first rear-view frame scanned out
 *   drops       camera frames produced during the event but never shown
 * All numbers go to one results.json (see tools/check_results.py). */
#include "rg.h"
#include "eval.h"
#include "plat.h"
#include "stats.h"
#include "thresholds.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define NUM(x) #x
#define STR(x) NUM(x)

struct scenario {
    const char *id;
    uint32_t mask;
    int drop_budget;
    const char *what;
};

static const struct scenario SCN[] = {
    {"F0_baseline", 0, RG_DROP_BUDGET_F0_baseline, "no fault (positive control)"},
    {"F1_ivi_crash", RG_F_CRASH, RG_DROP_BUDGET_F1_ivi_crash, "infotainment crash loop"},
    {"F2_mem_exhaust", RG_F_MEM, RG_DROP_BUDGET_F2_mem_exhaust, "infotainment memory exhaustion"},
    {"F3a_cpu_storm", RG_F_CPU, RG_DROP_BUDGET_F3a_cpu_storm, "CPU storm, normal priority"},
    {"F3b_cpu_storm_hiprio", RG_F_CPU_HI, RG_DROP_BUDGET_F3b_cpu_storm_hiprio,
     "CPU storm, FIFO priority above compositor"},
    {"F4_display_restart", RG_F_DISPKILL, RG_DROP_BUDGET_F4_display_restart,
     "display driver killed and restarted"},
    {"F5_queue_flood", RG_F_MQFLOOD, RG_DROP_BUDGET_F5_queue_flood, "HMI message queue flood"},
    {"F6_combined", RG_F_CRASH | RG_F_MEM | RG_F_CPU | RG_F_MQFLOOD | RG_F_DISPKILL,
     RG_DROP_BUDGET_F6_combined, "F1+F2+F3a+F4+F5 at once"},
};
#define NSCN (sizeof(SCN) / sizeof(SCN[0]))

struct result {
    const struct scenario *sc;
    int runs;
    double *lat_ms;
    int *drops;
    double *max_gap_ms;
    struct rg_event_res *ev;
    struct rg_summary sum;
    int timeouts, violations, pass_events;
    double pass_rate;
    uint32_t restarts[RG_NROLES];
    int skipped;
    const char *skip_reason;
};

static struct rg_shm *S;
static struct rg_rng g_rng = {1};
static unsigned g_seed0 = 1;
static struct rg_eval_cfg g_cfg;

static int rnd(int lo, int hi)               /* inclusive, reproducible */
{
    return rg_rng_range(&g_rng, lo, hi);
}

static int wait_roles_up(int64_t timeout_ns)
{
    int64_t end = rg_now_ns() + timeout_ns;
    while (rg_now_ns() < end) {
        int r, ok = 1;
        int64_t now = rg_now_ns();
        for (r = 0; r < RG_NROLES; r++) {
            int64_t hb = LD(&S->hb_ns[r]);
            if (hb == 0 || now - hb > 500000000LL)
                ok = 0;
        }
        if (ok)
            return 0;
        rg_sleep_ns(10000000LL);
    }
    return -1;
}

static void kill_display(void)
{
    pid_t p = LD(&S->pid[RG_ROLE_DISP]);
    if (p > 0)
        kill(p, SIGKILL);
}

static void run_event(const struct scenario *sc, struct result *res, int i)
{
    const int64_t ms = 1000000LL;
    int64_t t_rev, t_kill = 0, deadline, first = 0;
    uint32_t e;
    struct rg_event_obs obs;
    int killed = 0;
    uint32_t ivi_bits = sc->mask & ~(uint32_t)RG_F_DISPKILL;

    /* Sustained faults start 100..600 ms before the gear change. */
    if (ivi_bits) {
        ST(&S->fault_mask, ivi_bits);
        rg_sleep_ns((int64_t)rnd(100, 600) * ms);
    }

    e = LD(&S->epoch) + 1;
    ST(&S->epoch, e);
    t_rev = rg_now_ns();
    S->reverse_ts_ns = t_rev;
    ST(&S->reverse, 1);

    if (sc->mask & RG_F_DISPKILL) {
        int off = rnd(-200, 500);
        if (off <= 0) {
            kill_display();
            killed = 1;
        } else {
            t_kill = t_rev + off * ms;
        }
    }

    deadline = t_rev + (int64_t)RG_FIRST_FRAME_TIMEOUT_MS * ms;
    for (;;) {
        int64_t now = rg_now_ns();
        if (!killed && t_kill && now >= t_kill) {
            kill_display();
            killed = 1;
        }
        if (LD(&S->st_epoch) == e) {
            first = LD(&S->st_first_ts_ns);
            if (first)
                break;
        }
        if (now >= deadline)
            break;
        rg_sleep_ns(ms / 2);
    }
    /* A kill scheduled after the first frame still happens inside the hold. */
    while (!killed && t_kill && rg_now_ns() < t_rev + (int64_t)RG_HOLD_MS * ms) {
        if (rg_now_ns() >= t_kill) {
            kill_display();
            killed = 1;
        }
        rg_sleep_ns(ms / 2);
    }
    rg_sleep_until(t_rev + (int64_t)RG_HOLD_MS * ms);

    memset(&obs, 0, sizeof(obs));
    obs.cam_end_seq = LD(&S->cam_seq);
    ST(&S->reverse, 0);
    ST(&S->fault_mask, 0);
    rg_sleep_ns(3 * 1000000000LL / RG_DISPLAY_HZ);   /* let disp settle */

    /* Raw observation -> numbers: all arithmetic is in src/eval.c, which
     * is unit-tested against tests/vectors.json. */
    obs.t_rev_ns = t_rev;
    obs.first_ts_ns = first;
    if (first) {
        obs.first_seq = S->st_first_seq;
        obs.last_seq = S->st_prev_seq;
        obs.distinct = LD(&S->st_distinct);
        obs.max_gap_ns = S->st_max_gap_ns;
    }
    rg_eval_event(&g_cfg, &obs, &res->ev[i]);
    res->lat_ms[i] = res->ev[i].lat_ms;
    res->drops[i] = res->ev[i].drops;
    res->max_gap_ms[i] = res->ev[i].max_gap_ms;
}

static void finish(struct result *r)
{
    rg_summarize(&g_cfg, r->ev, r->runs, r->sc->drop_budget, &r->sum);
    r->violations = r->sum.violations;
    r->timeouts = r->sum.timeouts;
    r->pass_events = r->sum.pass_events;
    r->pass_rate = r->sum.pass_rate;
}

static const char *verdict(const struct result *r)
{
    if (r->skipped)
        return "SKIPPED";
    return r->sum.pass ? "PASS" : "FAIL";
}

static void json_str(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\')
            fputc('\\', f);
        if ((unsigned char)*s < 0x20)
            fputc(' ', f);
        else
            fputc(*s, f);
    }
    fputc('"', f);
}

static int write_json(const char *path, struct result *res, int nres, int rt_ok,
                      const char *label, uint32_t mem_cap)
{
    FILE *f;
    struct utsname u;
    int k, i;
    char tmp[1024];
    const char *build =
#if defined(__QNXNTO__)
        "qnx";
#elif defined(__linux__)
        "linux";
#elif defined(__CYGWIN__)
        "cygwin-msys2";
#else
        "posix-other";
#endif
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "w");
    if (!f)
        return -1;
    memset(&u, 0, sizeof(u));
    uname(&u);

    fprintf(f, "{\n  \"schema\": 1,\n");
    fprintf(f, "  \"data_notice\": \"SIMULATED DATA: camera frames are synthetic (camsim), not from a real camera. Timings are relative measurements on the platform below.\",\n");
    fprintf(f, "  \"platform\": {\"build\": \"%s\", \"plat\": \"%s\", \"seed\": %u, \"label\": ",
            build, rg_plat_name(), g_seed0);
    json_str(f, label);
    fprintf(f, ", \"sysname\": ");
    json_str(f, u.sysname);
    fprintf(f, ", \"release\": ");
    json_str(f, u.release);
    fprintf(f, ", \"version\": ");
    json_str(f, u.version);
    fprintf(f, ", \"machine\": ");
    json_str(f, u.machine);
    fprintf(f, ", \"cpus_online\": %ld, \"rt_priorities\": %s, \"mem_cap_mb\": %u},\n",
            sysconf(_SC_NPROCESSORS_ONLN), rt_ok ? "true" : "false", (unsigned)mem_cap);
    fprintf(f, "  \"thresholds\": {\"first_frame_deadline_ms\": %d, \"max_deadline_violations\": %d, "
               "\"min_event_pass_rate\": %s, \"camera_fps\": %d, \"display_hz\": %d, "
               "\"hold_ms\": %d, \"cool_ms\": %d, \"final_runs_per_scenario\": %d, "
               "\"linux_stop_loss_pass_rate\": %s},\n",
            RG_FIRST_FRAME_DEADLINE_MS, RG_MAX_DEADLINE_VIOLATIONS, STR(RG_MIN_EVENT_PASS_RATE),
            RG_CAMERA_FPS, RG_DISPLAY_HZ, RG_HOLD_MS, RG_COOL_MS, RG_FINAL_RUNS_PER_SCENARIO,
            STR(RG_LINUX_STOP_LOSS_PASS_RATE));
    fprintf(f, "  \"scenarios\": [\n");
    for (k = 0; k < nres; k++) {
        struct result *r = &res[k];
        fprintf(f, "    {\"id\": \"%s\", \"what\": ", r->sc->id);
        json_str(f, r->sc->what);
        fprintf(f, ", \"drop_budget_frames\": %d, \"runs\": %d, \"verdict\": \"%s\"",
                r->sc->drop_budget, r->runs, verdict(r));
        if (r->skipped) {
            fprintf(f, ", \"skip_reason\": ");
            json_str(f, r->skip_reason);
            fprintf(f, "}%s\n", k + 1 < nres ? "," : "");
            continue;
        }
        fprintf(f, ",\n     \"latency_ms\": {\"p50\": %.3f, \"p99\": %.3f, \"p99_9\": %.3f, "
                   "\"max\": %.3f, \"mean\": %.3f},\n",
                rg_percentile(r->lat_ms, (size_t)r->runs, 50.0),
                rg_percentile(r->lat_ms, (size_t)r->runs, 99.0),
                rg_percentile(r->lat_ms, (size_t)r->runs, 99.9),
                rg_max(r->lat_ms, (size_t)r->runs), rg_mean(r->lat_ms, (size_t)r->runs));
        fprintf(f, "     \"deadline_violations\": %d, \"timeouts\": %d, \"pass_events\": %d, "
                   "\"pass_rate\": %.6f,\n",
                r->violations, r->timeouts, r->pass_events, r->pass_rate);
        fprintf(f, "     \"restarts\": {\"camsim\": %u, \"rvc\": %u, \"disp\": %u, \"ivi\": %u},\n",
                r->restarts[RG_ROLE_CAM], r->restarts[RG_ROLE_RVC], r->restarts[RG_ROLE_DISP],
                r->restarts[RG_ROLE_IVI]);
        fprintf(f, "     \"samples_latency_ms\": [");
        for (i = 0; i < r->runs; i++)
            fprintf(f, "%s%.3f", i ? "," : "", r->lat_ms[i]);
        fprintf(f, "],\n     \"samples_drops\": [");
        for (i = 0; i < r->runs; i++)
            fprintf(f, "%s%d", i ? "," : "", r->drops[i]);
        fprintf(f, "],\n     \"samples_max_gap_ms\": [");
        for (i = 0; i < r->runs; i++)
            fprintf(f, "%s%.3f", i ? "," : "", r->max_gap_ms[i]);
        fprintf(f, "]}%s\n", k + 1 < nres ? "," : "");
    }
    fprintf(f, "  ]\n}\n");
    if (fclose(f) != 0)
        return -1;
    return rename(tmp, path);
}

static void usage(void)
{
    fprintf(stderr,
            "usage: rguard bench [--scenario ID|all] [--runs N] [--out results.json]\n"
            "                    [--mem-cap-mb MB (0 = until malloc fails; VM only)]\n"
            "                    [--storm-threads N] [--seed N] [--label TEXT]\n"
            "scenarios:");
    {
        size_t k;
        for (k = 0; k < NSCN; k++)
            fprintf(stderr, " %s", SCN[k].id);
    }
    fprintf(stderr, "\n");
}

int rg_bench(int argc, char **argv)
{
    const char *want = "all", *out = "results.json", *label = "unlabeled";
    int runs = 20, i, nres = 0, rt_ok;
    uint32_t mem_cap = 1024, storm = 0;
    struct result res[NSCN];
    int hmi_ok;
    int verbose = getenv("RG_VERBOSE") && !strcmp(getenv("RG_VERBOSE"), "1");
    pid_t sup;
    size_t k;

    for (i = 0; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--scenario") && v) { want = v; i++; }
        else if (!strcmp(a, "--runs") && v) { runs = atoi(v); i++; }
        else if (!strcmp(a, "--out") && v) { out = v; i++; }
        else if (!strcmp(a, "--mem-cap-mb") && v) { mem_cap = (uint32_t)strtoul(v, NULL, 10); i++; }
        else if (!strcmp(a, "--storm-threads") && v) { storm = (uint32_t)strtoul(v, NULL, 10); i++; }
        else if (!strcmp(a, "--seed") && v) { g_seed0 = (unsigned)strtoul(v, NULL, 10); i++; }
        else if (!strcmp(a, "--label") && v) { label = v; i++; }
        else { usage(); return 2; }
    }
    if (runs < 1) {
        usage();
        return 2;
    }

    rg_eval_default_cfg(&g_cfg);
    g_cfg.timeout_ms = RG_FIRST_FRAME_TIMEOUT_MS;
    g_cfg.inflight_allow = RG_INFLIGHT_ALLOW;
    rg_rng_seed(&g_rng, g_seed0);

    S = rg_shm_open(1);
    if (!S)
        return 1;
    S->mem_cap_mb = mem_cap;
    S->storm_threads = storm;

    hmi_ok = rg_plat_hmi_create() == 0;
    if (!hmi_ok)
        rg_log("bench", "HMI channel unavailable (F5 will be skipped)");

    sup = fork();
    if (sup == 0) {
        char *av[3];
        av[0] = (char *)rg_self_path();
        av[1] = "supervise";
        av[2] = NULL;
        execv(av[0], av);
        _exit(127);
    }
    rt_ok = rg_set_rt(RG_PRIO_BENCH) == 0;
    if (!rt_ok)
        rg_log("bench", "SCHED_FIFO not permitted: timings are best effort (results.json says so)");
    rg_lock_memory();

    if (wait_roles_up(5000000000LL) != 0) {
        rg_log("bench", "roles did not come up within 5 s");
        ST(&S->stop, 1);
        waitpid(sup, NULL, 0);
        return 1;
    }
    rg_log("bench", "SIMULATED camera data. %d run(s) per scenario, label=%s", runs, label);

    for (k = 0; k < NSCN; k++) {
        const struct scenario *sc = &SCN[k];
        struct result *r;
        uint32_t before[RG_NROLES];
        int r2;
        if (strcmp(want, "all") && strcmp(want, sc->id))
            continue;
        r = &res[nres++];
        memset(r, 0, sizeof(*r));
        r->sc = sc;
        if ((sc->mask & RG_F_MQFLOOD) && !hmi_ok) {
            r->skipped = 1;
            r->skip_reason = "HMI channel (POSIX message queue) unavailable on this platform";
            continue;
        }
        r->runs = runs;
        r->lat_ms = calloc((size_t)runs, sizeof(double));
        r->drops = calloc((size_t)runs, sizeof(int));
        r->max_gap_ms = calloc((size_t)runs, sizeof(double));
        r->ev = calloc((size_t)runs, sizeof(*r->ev));
        if (!r->lat_ms || !r->drops || !r->max_gap_ms || !r->ev) {
            rg_log("bench", "out of memory");
            return 1;
        }
        for (r2 = 0; r2 < RG_NROLES; r2++)
            before[r2] = LD(&S->restarts[r2]);
        for (i = 0; i < runs; i++) {
            run_event(sc, r, i);
            if (verbose)                        /* RG_VERBOSE=1: one line per event (demo) */
                fprintf(stderr, "[bench] %s event %3d/%d: first frame %7.1f ms, dropped %d, %s\n",
                        sc->id, i + 1, runs, r->ev[i].lat_ms, r->ev[i].drops,
                        r->ev[i].lat_ms > RG_FIRST_FRAME_DEADLINE_MS || r->ev[i].drops > sc->drop_budget
                            ? "MISS" : "ok");
            rg_sleep_ns((int64_t)RG_COOL_MS * 1000000LL);
            if (wait_roles_up(3000000000LL) != 0)
                rg_log("bench", "warning: a role is not heartbeating after event %d", i);
        }
        for (r2 = 0; r2 < RG_NROLES; r2++)
            r->restarts[r2] = LD(&S->restarts[r2]) - before[r2];
        finish(r);
        rg_log("bench", "%-22s p99=%.1f ms max=%.1f ms violations=%d pass_rate=%.4f %s", sc->id,
               rg_percentile(r->lat_ms, (size_t)runs, 99.0), rg_max(r->lat_ms, (size_t)runs),
               r->violations, r->pass_rate, verdict(r));
        if (write_json(out, res, nres, rt_ok, label, mem_cap) != 0)
            rg_log("bench", "could not write %s", out);
    }
    if (nres == 0) {
        usage();
    } else if (write_json(out, res, nres, rt_ok, label, mem_cap) != 0) {
        rg_log("bench", "could not write %s", out);
    }

    rg_log("bench", "plat=%s frame_pulses=%llu frame_timeouts=%llu hmi_sent=%llu hmi_drained=%llu",
           rg_plat_name(), (unsigned long long)LD(&S->frame_pulses),
           (unsigned long long)LD(&S->frame_timeouts), (unsigned long long)LD(&S->hmi_sent),
           (unsigned long long)LD(&S->hmi_drained));
    ST(&S->stop, 1);
    waitpid(sup, NULL, 0);
    rg_plat_hmi_destroy();
    shm_unlink(RG_SHM_NAME);
    return nres ? 0 : 2;
}
