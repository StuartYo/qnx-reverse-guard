/* syntax-check stub, NOT the real header */
#pragma once
#include <sys/neutrino.h>
typedef struct _dispatch dispatch_t; typedef struct _name_attach { dispatch_t *dpp; int chid; int mntid; int zero[2]; } name_attach_t;
name_attach_t *name_attach(dispatch_t*, const char*, unsigned); int name_open(const char*, int); int name_close(int);
