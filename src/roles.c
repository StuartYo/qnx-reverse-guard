/* camsim, rvc, disp: the protected rear-view path. */
#include "rg.h"

#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* ---------------- camsim: SIMULATED camera source ----------------------- */
/* Synthetic frames only: a moving gradient plus a fixed block pattern that
 * spells "SIM" in the top-left corner. No real camera is involved. */

static const uint8_t SIM_GLYPHS[5][11] = {
    {1,1,1,0,1,1,1,0,1,0,1},
    {1,0,0,0,0,1,0,0,1,1,1},
    {1,1,1,0,0,1,0,0,1,0,1},
    {0,0,1,0,0,1,0,0,1,0,1},
    {1,1,1,0,1,1,1,0,1,0,1},
};

static void draw_sim_mark(uint8_t *px)
{
    int gy, gx, y, x;
    for (gy = 0; gy < 5; gy++)
        for (gx = 0; gx < 11; gx++)
            for (y = 0; y < 3; y++)
                for (x = 0; x < 3; x++)
                    px[(2 + gy * 3 + y) * RG_W + (2 + gx * 3 + x)] =
                        SIM_GLYPHS[gy][gx] ? 255 : 0;
}

int rg_camsim(void)
{
    struct rg_shm *s = rg_shm_open(0);
    int64_t period = 1000000000LL / 30, next;
    uint64_t seq;
    if (!s)
        return 1;
    if (rg_set_rt(RG_PRIO_CAM) != 0)
        rg_log("camsim", "SCHED_FIFO not permitted; running best effort");
    rg_lock_memory();
    rg_log("camsim", "SIMULATED camera source started (synthetic frames, %dx%d @30fps)", RG_W, RG_H);

    seq = LD(&s->cam_seq);
    next = rg_now_ns();
    while (!LD(&s->stop)) {
        struct rg_frame *f;
        int y, x;
        seq++;
        f = &s->cam[seq % RG_RING];
        ST(&f->seq, 0);                    /* mark slot as being written */
        for (y = 0; y < RG_H; y++)
            for (x = 0; x < RG_W; x++)
                f->px[y * RG_W + x] = (uint8_t)(x + y + seq * 3);
        draw_sim_mark(f->px);
        f->ts_ns = rg_now_ns();
        f->sum = rg_sum(f->px, sizeof(f->px));
        ST(&f->seq, seq);
        ST(&s->cam_seq, seq);
        ST(&s->hb_ns[RG_ROLE_CAM], rg_now_ns());
        next += period;
        rg_sleep_until(next);
    }
    return 0;
}

/* ---------------- rvc: rear-view compositor ------------------------------ */

static uint8_t g_compose[RG_W * RG_H];

static int grab_frame(struct rg_shm *s, uint64_t seq)
{
    struct rg_frame *f = &s->cam[seq % RG_RING];
    if (LD(&f->seq) != seq)
        return -1;
    memcpy(g_compose, f->px, sizeof(g_compose));
    if (LD(&f->seq) != seq)                /* writer lapped us mid-copy */
        return -1;
    if (rg_sum(g_compose, sizeof(g_compose)) != f->sum)
        return -1;
    return 0;
}

static void overlay_guidelines(void)
{
    /* Two converging parking guide lines. */
    int y;
    for (y = RG_H / 2; y < RG_H; y++) {
        int off = (y - RG_H / 2) / 2;
        g_compose[y * RG_W + (RG_W / 4 - off)] = 255;
        g_compose[y * RG_W + (3 * RG_W / 4 + off)] = 255;
    }
}

int rg_rvc(void)
{
    struct rg_shm *s = rg_shm_open(0);
    mqd_t mq;
    char msg[RG_MQ_MSGSIZE];
    uint64_t last_seq = 0;
    uint32_t last_epoch = 0;
    int64_t next;
    if (!s)
        return 1;
    if (rg_set_rt(RG_PRIO_RVC) != 0)
        rg_log("rvc", "SCHED_FIFO not permitted; running best effort");
    rg_lock_memory();
    mq = mq_open(RG_MQ_NAME, O_RDONLY | O_NONBLOCK);
    if (mq == (mqd_t)-1)
        rg_log("rvc", "mq_open: %s (HMI queue disabled)", strerror(errno));

    next = rg_now_ns();
    while (!LD(&s->stop)) {
        int i;
        /* Bounded HMI work per tick: a flooding client cannot starve frames. */
        if (mq != (mqd_t)-1)
            for (i = 0; i < RG_HMI_DRAIN_PER_TICK; i++) {
                if (mq_receive(mq, msg, sizeof(msg), NULL) < 0)
                    break;
                INC(&s->hmi_drained);
            }

        if (LD(&s->reverse)) {
            uint32_t e = LD(&s->epoch);
            uint64_t seq = LD(&s->cam_seq);
            if ((seq != last_seq || e != last_epoch) && grab_frame(s, seq) == 0) {
                overlay_guidelines();
                ST(&s->out_word, RG_OUT_PACK(e, seq));
                last_seq = seq;
                last_epoch = e;
            }
        }
        ST(&s->hb_ns[RG_ROLE_RVC], rg_now_ns());
        next += RG_RVC_POLL_NS;
        if (next < rg_now_ns())
            next = rg_now_ns();
        rg_sleep_until(next);
    }
    if (mq != (mqd_t)-1)
        mq_close(mq);
    return 0;
}

/* ---------------- disp: display driver simulator ------------------------- */

int rg_disp(void)
{
    struct rg_shm *s = rg_shm_open(0);
    int64_t period = 1000000000LL / 60, next;
    if (!s)
        return 1;
    if (rg_set_rt(RG_PRIO_DISP) != 0)
        rg_log("disp", "SCHED_FIFO not permitted; running best effort");
    rg_lock_memory();

    next = rg_now_ns();
    while (!LD(&s->stop)) {
        int64_t now = rg_now_ns();
        if (LD(&s->reverse)) {
            uint32_t e = LD(&s->epoch);
            uint64_t w = LD(&s->out_word);
            if (LD(&s->st_epoch) != e) {       /* new backing event: reset */
                s->st_first_seq = 0;
                s->st_prev_seq = 0;
                s->st_distinct = 0;
                s->st_last_change_ns = 0;
                s->st_max_gap_ns = 0;
                ST(&s->st_first_ts_ns, 0);
                ST(&s->st_epoch, e);
            }
            if (RG_OUT_EPOCH(w) == e) {        /* scan out a rear-view frame */
                uint64_t seq = RG_OUT_SEQ(w);
                if (LD(&s->st_first_ts_ns) == 0) {
                    s->st_first_seq = seq;
                    s->st_prev_seq = seq;
                    s->st_distinct = 1;
                    s->st_last_change_ns = now;
                    ST(&s->st_first_ts_ns, now);
                } else if (seq != s->st_prev_seq) {
                    int64_t gap = now - s->st_last_change_ns;
                    if (gap > s->st_max_gap_ns)
                        s->st_max_gap_ns = gap;
                    s->st_prev_seq = seq;
                    s->st_last_change_ns = now;
                    INC(&s->st_distinct);
                }
            }
        }
        ST(&s->hb_ns[RG_ROLE_DISP], rg_now_ns());
        next += period;
        if (next < rg_now_ns())
            next = rg_now_ns();
        rg_sleep_until(next);
    }
    return 0;
}
