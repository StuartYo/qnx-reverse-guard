#include "rg.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    const char *role = argc > 1 ? argv[1] : "";
    rg_set_self_path(argv[0]);
    if (!strcmp(role, "bench"))     return rg_bench(argc - 2, argv + 2);
    if (!strcmp(role, "supervise")) return rg_supervise();
    if (!strcmp(role, "camsim"))    return rg_camsim();
    if (!strcmp(role, "rvc"))       return rg_rvc();
    if (!strcmp(role, "disp"))      return rg_disp();
    if (!strcmp(role, "ivi"))       return rg_ivi();
    fprintf(stderr,
            "rguard: rear-view camera deadline guard (camera data is SIMULATED)\n"
            "usage: rguard bench [options]   (run 'rguard bench --help' for options)\n"
            "internal roles: supervise camsim rvc disp ivi\n");
    return 2;
}
