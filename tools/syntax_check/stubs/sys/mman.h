/* syntax-check stub, NOT the real header */
#pragma once
#include <sys/types.h>
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_FAILED ((void*)-1)
#define MCL_CURRENT 1
#define MCL_FUTURE 2
int shm_open(const char*, int, mode_t); int shm_unlink(const char*); void *mmap(void*, size_t, int, int, int, off_t);
int munmap(void*, size_t); int mlockall(int);
