#include <stdio.h>
#include <stdlib.h>
#include "hal.h"

/* Scans come from stdin. Temperature comes from a file you can edit live:
 *   echo 9.5 > sim_temp.txt     (path override: TRACERX_SIM_TEMP_FILE) */

int hal_scan_line(char *buf, size_t n)
{
    return fgets(buf, (int)n, stdin) ? 0 : -1;
}

int hal_temp_c(double *t)
{
    const char *p = getenv("TRACERX_SIM_TEMP_FILE");
    FILE *f = fopen(p ? p : "sim_temp.txt", "r");
    if (!f) { *t = 5.0; return 0; }
    int ok = fscanf(f, "%lf", t) == 1;
    fclose(f);
    return ok ? 0 : -1;
}

void hal_alarm(int on)
{
    fprintf(stderr, "[hal] alarm %s\n", on ? "ON" : "OFF");
}
