/* Frozen pass/fail thresholds. Must match config/thresholds.json
 * (tools/check_results.py compares the two). Frozen 2026-11-06. */
#ifndef RG_THRESHOLDS_H
#define RG_THRESHOLDS_H

#define RG_FIRST_FRAME_DEADLINE_MS 2000   /* FMVSS 111 S5.5.3 */
#define RG_MAX_DEADLINE_VIOLATIONS 0
#define RG_MIN_EVENT_PASS_RATE     0.999
#define RG_CAMERA_FPS              30
#define RG_DISPLAY_HZ              60
#define RG_HOLD_MS                 1000
#define RG_COOL_MS                 200
#define RG_FINAL_RUNS_PER_SCENARIO 10000
#define RG_LINUX_STOP_LOSS_PASS_RATE 0.95

/* Per-scenario dropped-frame budget per reverse event. */
#define RG_DROP_BUDGET_F0_baseline          0
#define RG_DROP_BUDGET_F1_ivi_crash         0
#define RG_DROP_BUDGET_F2_mem_exhaust       0
#define RG_DROP_BUDGET_F3a_cpu_storm        0
#define RG_DROP_BUDGET_F3b_cpu_storm_hiprio 0
#define RG_DROP_BUDGET_F4_display_restart   15
#define RG_DROP_BUDGET_F5_queue_flood       0
#define RG_DROP_BUDGET_F6_combined          15
/* Frozen 2026-11-07, scenarios not implemented yet (docs/faults.md). */
#define RG_DROP_BUDGET_F7_priority_inversion 0
#define RG_DROP_BUDGET_F4K_kernel_display_fault_linux 15

#endif
