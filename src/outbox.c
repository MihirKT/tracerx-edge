#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "outbox.h"

int outbox_batch(const char *path, long offset, int max_events,
                 char *body, size_t cap, long *next)
{
    *next = offset;
    FILE *f = fopen(path, "r");
    if (!f) return 0; /* no outbox yet = nothing to send */
    /* shortcut: assumes the outbox is append-only, never rotated; add rotation
     * handling (and a new seq base) before running this unattended for months. */
    if (fseek(f, offset, SEEK_SET)) { fclose(f); return -1; }

    size_t used = (size_t)snprintf(body, cap, "{\"events\":[");
    char *line = NULL;
    size_t lcap = 0;
    ssize_t len;
    int n = 0;
    long pos = offset;

    while (n < max_events && (len = getline(&line, &lcap, f)) > 0) {
        if (line[len - 1] != '\n') break; /* writer mid-line: take it next round */
        long line_off = pos;
        pos += len;
        line[len - 1] = '\0';
        if (line[0] != '{' || line[1] == '}') { *next = pos; continue; } /* skip junk, don't stall */

        size_t need = (size_t)snprintf(NULL, 0, "%s{\"seq\":%ld,%s", n ? "," : "", line_off, line + 1);
        if (used + need + 3 > cap) break; /* +3 for "]}" and NUL; rest goes next batch */
        used += (size_t)snprintf(body + used, cap - used, "%s{\"seq\":%ld,%s", n ? "," : "", line_off, line + 1);
        n++;
        *next = pos;
    }
    free(line);
    fclose(f);
    snprintf(body + used, cap - used, "]}");
    return n;
}

int offset_load(const char *path, long *off)
{
    *off = 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int ok = fscanf(f, "%ld", off) == 1;
    fclose(f);
    return ok ? 0 : -1;
}

int offset_save(const char *path, long off)
{
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "%ld\n", off);
    if (fclose(f)) return -1;
    return rename(tmp, path);
}
