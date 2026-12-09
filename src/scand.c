/* scand: read pack scans, verify offline, log result to stdout + outbox. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "gs1.h"
#include "hal.h"
#include "notify.h"
#include "verify.h"

static void json_str(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c < 0x20) { fprintf(f, "\\u%04x", c); continue; }
        if (c == '"' || c == '\\') fputc('\\', f);
        fputc(c, f);
    }
    fputc('"', f);
}

static void emit(FILE *f, const gs1_t *g, const char *status, long ts)
{
    fprintf(f, "{\"type\":\"scan\",\"ts\":%ld,\"status\":\"%s\",\"gtin\":", ts, status);
    json_str(f, g->gtin);
    fputs(",\"serial\":", f); json_str(f, g->serial);
    fputs(",\"lot\":", f);    json_str(f, g->lot);
    fputs(",\"expiry\":", f); json_str(f, g->expiry);
    fputs("}\n", f);
    fflush(f);
}

int main(int argc, char **argv)
{
    if (argc != 4) {
        fprintf(stderr, "usage: %s SERIALS RECALLS OUTBOX\n", argv[0]);
        return 2;
    }
    if (verify_load(argv[1], argv[2])) {
        fprintf(stderr, "scand: cannot load %s / %s\n", argv[1], argv[2]);
        return 1;
    }
    FILE *outbox = fopen(argv[3], "a");
    if (!outbox) { perror(argv[3]); return 1; }
    notify_init();

    char line[256];
    while (hal_scan_line(line, sizeof line) == 0) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!line[0]) continue;

        time_t now = time(NULL);
        char today[7];
        strftime(today, sizeof today, "%y%m%d", localtime(&now));

        gs1_t g;
        vstatus_t st = gs1_parse(line, &g) == GS1_OK ? verify_check(&g, today) : V_BADCODE;
        if (st == V_BADCODE) memset(&g, 0, sizeof g);
        hal_alarm(st != V_VALID);
        emit(stdout, &g, vstatus_name(st), (long)now);
        emit(outbox, &g, vstatus_name(st), (long)now);
        notify_scan(st, g.gtin, g.serial);
    }
    fclose(outbox);
    return 0;
}
