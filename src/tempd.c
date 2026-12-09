/* tempd: fixed-rate cold-chain monitor (1 Hz, SCHED_FIFO when allowed). */
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "coldchain.h"
#include "hal.h"
#include "notify.h"

static void event(FILE *f, const char *type, long ts, double t)
{
    fprintf(f, "{\"type\":\"%s\",\"ts\":%ld,\"c\":%.2f}\n", type, ts, t);
    fflush(f);
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "usage: %s OUTBOX [SAMPLES]   (SAMPLES 0/omitted = run forever)\n", argv[0]);
        return 2;
    }
    FILE *outbox = fopen(argv[1], "a");
    if (!outbox) { perror(argv[1]); return 1; }
    notify_init();
    long samples = argc == 3 ? strtol(argv[2], NULL, 10) : 0;

    struct sched_param sp = { .sched_priority = 20 };
    if (sched_setscheduler(0, SCHED_FIFO, &sp))
        perror("tempd: SCHED_FIFO unavailable, running best-effort");

    coldchain_t cc;
    coldchain_init(&cc, 2.0, 8.0, 3);

    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    for (long i = 0; samples == 0 || i < samples; i++) {
        long now = (long)time(NULL);
        double t;
        if (hal_temp_c(&t)) {
            hal_alarm(1); /* a blind fridge is an excursion risk */
            event(outbox, "sensor_fault", now, 0.0);
            fprintf(stderr, "tempd: sensor read failed\n");
        } else {
            if (coldchain_step(&cc, t)) {
                hal_alarm(cc.alarm);
                event(outbox, cc.alarm ? "excursion_start" : "excursion_end", now, t);
            }
            notify_temp(t, cc.alarm);
            printf("{\"type\":\"temp\",\"ts\":%ld,\"c\":%.2f,\"alarm\":%s}\n",
                   now, t, cc.alarm ? "true" : "false");
            fflush(stdout);
        }
        next.tv_sec += 1;
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL) == EINTR)
            ;
    }
    fclose(outbox);
    return 0;
}
