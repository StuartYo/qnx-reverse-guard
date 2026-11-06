/* eval: the pure decision logic of the harness, with no OS calls.
 *
 * Everything that turns raw observations into numbers and verdicts lives
 * here, so it can be unit-tested on any machine and mirrored exactly by
 * tools/rg_eval.py (Python). tests/vectors.json holds shared test vectors;
 * tests/test_eval.c (C) and tests/test_eval.py (Python) must both pass them.
 */
#ifndef RG_EVAL_H
#define RG_EVAL_H

#include <stdint.h>

/* Reproducible fault schedule: 32-bit LCG, same constants as the Python
 * mirror. rg_rng_range() is inclusive on both ends. */
struct rg_rng {
    uint32_t s;
};
void rg_rng_seed(struct rg_rng *r, uint32_t seed);
int  rg_rng_range(struct rg_rng *r, int lo, int hi);

/* Raw observation of one backing event, as read from shared memory. */
struct rg_event_obs {
    int64_t  t_rev_ns;      /* reverse selected */
    int64_t  first_ts_ns;   /* first rear-view frame scanned out; 0 = none */
    uint64_t first_seq;     /* camera sequence number of that frame */
    uint64_t last_seq;      /* camera sequence number of the last frame shown */
    uint64_t cam_end_seq;   /* newest camera frame at the end of the hold */
    uint32_t distinct;      /* distinct camera frames shown during the hold */
    int64_t  max_gap_ns;    /* longest time one frame stayed on screen */
};

struct rg_event_res {
    double lat_ms;
    int    drops;
    double max_gap_ms;
    int    timeout;         /* no frame at all within the timeout */
};

/* Parameters the evaluation depends on (normally from thresholds.h). */
struct rg_eval_cfg {
    int deadline_ms;        /* 2000, FMVSS 111 S5.5.3 */
    int timeout_ms;         /* 4000: no frame by then = timeout */
    int camera_fps;         /* 30 */
    int hold_ms;            /* 1000 */
    int inflight_allow;     /* 1 frame may be in flight at the cut-off */
    int max_violations;     /* 0 */
    double min_pass_rate;   /* 0.999 */
};
void rg_eval_default_cfg(struct rg_eval_cfg *c);

void rg_eval_event(const struct rg_eval_cfg *c, const struct rg_event_obs *o,
                   struct rg_event_res *r);

struct rg_summary {
    int runs, violations, timeouts, pass_events;
    double pass_rate;
    int pass;               /* scenario verdict: 1 PASS, 0 FAIL */
};
void rg_summarize(const struct rg_eval_cfg *c, const struct rg_event_res *ev, int n,
                  int drop_budget, struct rg_summary *s);

/* Stop-loss rule against the Linux baseline: 1 when the baseline reaches
 * `bar` in every main scenario (the comparison then has no story). */
int rg_stop_loss(const double *pass_rates, int n, double bar);

#endif
