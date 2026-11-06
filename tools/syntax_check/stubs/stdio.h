/* syntax-check stub, NOT the real header */
#pragma once
#include <stddef.h>
#include <stdarg.h>
typedef struct FILE FILE; extern FILE *stderr, *stdout;
int printf(const char*, ...); int fprintf(FILE*, const char*, ...); int vfprintf(FILE*, const char*, va_list);
int snprintf(char*, size_t, const char*, ...); int fputc(int, FILE*); int fputs(const char*, FILE*);
FILE *fopen(const char*, const char*); int fclose(FILE*); int rename(const char*, const char*);
int puts(const char*); void perror(const char*);
