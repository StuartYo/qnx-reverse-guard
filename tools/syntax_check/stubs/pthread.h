/* syntax-check stub, NOT the real header */
#pragma once
#include <sched.h>
typedef unsigned long pthread_t; typedef struct { int x; } pthread_attr_t;
#define PTHREAD_EXPLICIT_SCHED 1
pthread_t pthread_self(void); int pthread_setschedparam(pthread_t, int, const struct sched_param*);
int pthread_create(pthread_t*, const pthread_attr_t*, void *(*)(void*), void*); int pthread_join(pthread_t, void**);
int pthread_detach(pthread_t); int pthread_attr_init(pthread_attr_t*); int pthread_attr_setinheritsched(pthread_attr_t*, int);
int pthread_attr_setschedpolicy(pthread_attr_t*, int); int pthread_attr_setschedparam(pthread_attr_t*, const struct sched_param*);
int pthread_getschedparam(pthread_t, int*, struct sched_param*);
