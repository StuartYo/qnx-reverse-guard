/* syntax-check stub, NOT the real header */
#pragma once
struct sched_param { int sched_priority; };
#define SCHED_OTHER 0
#define SCHED_FIFO 1
int sched_get_priority_min(int);
