/* syntax-check stub, NOT the real header */
#pragma once
#include <sys/types.h>
pid_t fork(void); int execv(const char*, char *const[]); void _exit(int); pid_t getpid(void); int close(int);
int ftruncate(int, off_t); long sysconf(int);
#define _SC_NPROCESSORS_ONLN 84
int usleep(unsigned);
