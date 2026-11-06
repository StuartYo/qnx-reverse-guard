#include "eval.h"
#include "thresholds.h"

void rg_rng_seed(struct rg_rng *r, uint32_t seed)
{
    r->s = seed;
}

int rg_rng_range(struct rg_rng *r, int lo, int hi)
{
    r->s = r->s * 1103515245u + 12345u;
    return lo + (int)((r->s >> 16) % (uint32_t)(hi - lo + 1));
}

void rg_eval_default_cfg(struct rg_eval_cfg *c)
{
    c->deadline_ms = RG_FIRST_FRAME_DEADLINE_MS;
    c->timeout_ms = 4000;
    c->camera_fps = RG_CAMERA_FPS;
    c->hold_ms = RG_HOLD_MS;
    c->inflight_allow = 1;
    c->max_violations = RG_MAX_DEADLINE_VIOLATIONS;
    c->min_pass_rate = RG_MIN_EVENT_PASS_RATE;
}

void rg_eval_event(const struct rg_eval_cfg *c, const struct rg_event_obs *o,
                   struct rg_event_res *r)
{
    int64_t lat_ns = o->first_ts_ns - o->t_rev_ns;
    if (o->first_ts_ns == 0 || lat_ns > (int64_t)c->timeout_ms * 1000000LL) {
        r->lat_ms = (double)c->timeout_ms;
        r->drops = c->camera_fps * c->hold_ms / 1000;   /* nothing shown */
        r->max_gap_ms = (double)c->hold_ms;
        r->timeout = 1;
        return;
    }
    {
        /* Gaps between the first and the last frame shown are drops. Frames
         * newer than the last one shown are drops too, except the one that
         * may still be on its way to the screen at the cut-off. The day-1
         * formula subtracted that allowance even when the last frame had
         * been shown, which could hide one real drop; fixed 2026-11-07,
         * before any measurement (docs/faults.md). */
        int64_t gaps = (int64_t)(o->last_seq - o->first_seq + 1) - (int64_t)o->distinct;
        int64_t tail = (int64_t)(o->cam_end_seq - o->last_seq) - c->inflight_allow;
        r->drops = (int)((gaps > 0 ? gaps : 0) + (tail > 0 ? tail : 0));
    }
    r->lat_ms = (double)lat_ns / 1e6;
    r->max_gap_ms = (double)o->max_gap_ns / 1e6;
    r->timeout = 0;
}

void rg_summarize(const struct rg_eval_cfg *c, const struct rg_event_res *ev, int n,
                  int drop_budget, struct rg_summary *s)
{
    int i;
    s->runs = n;
    s->violations = s->timeouts = s->pass_events = 0;
    for (i = 0; i < n; i++) {
        int late = ev[i].lat_ms > (double)c->deadline_ms;
        s->violations += late;
        s->timeouts += ev[i].timeout;
        if (!late && ev[i].drops <= drop_budget)
            s->pass_events++;
    }
    s->pass_rate = n ? (double)s->pass_events / (double)n : 0.0;
    s->pass = n > 0 && s->violations <= c->max_violations && s->pass_rate >= c->min_pass_rate;
}

int rg_stop_loss(const double *pass_rates, int n, double bar)
{
    int i;
    if (n <= 0)
        return 0;
    for (i = 0; i < n; i++)
        if (!(pass_rates[i] >= bar))
            return 0;
    return 1;
}
