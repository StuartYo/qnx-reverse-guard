/* syntax-check stub, NOT the real header */
#pragma once
#include <stddef.h>
void *malloc(size_t); void *calloc(size_t, size_t); void free(void*); void abort(void); int atoi(const char*);
unsigned long strtoul(const char*, char**, int); char *realpath(const char*, char*); char *getenv(const char*);
void qsort(void*, size_t, size_t, int (*)(const void*, const void*));
void perror(const char*);
