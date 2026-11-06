/* C side of the shared test vectors (tests/vectors.json -> tests/vectors.h).
 * The Python mirror (tools/rg_eval.py) passes the same vectors in
 * tests/test_eval.py, so the two implementations cannot drift apart. */
#include <math.h>
#include <stdio.h>
#include "../src/eval.h"
#include "vectors.h"

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))
static int fails, checks;

static void near(const char *what, const char *name, double got, double want)
{
    checks++;
    if (fabs(got - want) > 1e-6) {
        printf("FAIL %s [%s]: got %.6f want %.6f\n", what, name, got, want);
        fails++;
    }
}

int main(void)
{
    struct rg_eval_cfg c;
    int i, k;
    rg_eval_default_cfg(&c);

    for (i = 0; i < N(VEC_EVENTS); i++) {
        struct rg_event_res r;
        rg_eval_event(&c, &VEC_EVENTS[i].obs, &r);
        near("lat_ms", VEC_EVENTS[i].name, r.lat_ms, VEC_EVENTS[i].want.lat_ms);
        near("drops", VEC_EVENTS[i].name, r.drops, VEC_EVENTS[i].want.drops);
        near("max_gap_ms", VEC_EVENTS[i].name, r.max_gap_ms, VEC_EVENTS[i].want.max_gap_ms);
        near("timeout", VEC_EVENTS[i].name, r.timeout, VEC_EVENTS[i].want.timeout);
    }
    for (i = 0; i < N(VEC_SUMS); i++) {
        struct rg_event_res ev[8];
        struct rg_summary s;
        const struct vec_sum *v = &VEC_SUMS[i];
        for (k = 0; k < v->n; k++)
            rg_eval_event(&c, &VEC_EVENTS[v->idx[k]].obs, &ev[k]);
        rg_summarize(&c, ev, v->n, v->budget, &s);
        near("violations", v->name, s.violations, v->want.violations);
        near("timeouts", v->name, s.timeouts, v->want.timeouts);
        near("pass_events", v->name, s.pass_events, v->want.pass_events);
        near("pass_rate", v->name, s.pass_rate, v->want.pass_rate);
        near("verdict", v->name, s.pass, v->want.pass);
    }
    for (i = 0; i < N(VEC_RNG); i++) {
        struct rg_rng g;
        rg_rng_seed(&g, VEC_RNG[i].seed);
        for (k = 0; k < VEC_RNG[i].n; k++)
            near("rng", "seed", rg_rng_range(&g, VEC_RNG[i].lo, VEC_RNG[i].hi), VEC_RNG[i].want[k]);
    }
    for (i = 0; i < N(VEC_STOP); i++)
        near("stop_loss", "case", rg_stop_loss(VEC_STOP[i].rates, VEC_STOP[i].n, VEC_STOP[i].bar),
             VEC_STOP[i].want);

    printf(fails ? "test_eval: %d of %d checks failed\n" : "test_eval: all %d checks passed\n",
           fails ? fails : checks, checks);
    return fails != 0;
}
