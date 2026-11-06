/* syntax-check stub, NOT the real header */
#pragma once
#include <sys/types.h>
struct timespec { time_t tv_sec; long tv_nsec; };
#define CLOCK_MONOTONIC 1
#define TIMER_ABSTIME 1
int clock_gettime(clockid_t, struct timespec*); int clock_nanosleep(clockid_t, int, const struct timespec*, struct timespec*);
