/* syntax-check stub, NOT the real header */
#pragma once
struct rlimit { unsigned long rlim_cur, rlim_max; };
#define RLIMIT_CORE 4
int setrlimit(int, const struct rlimit*);
