#ifndef COLDCHAIN_H
#define COLDCHAIN_H

typedef struct {
    double lo, hi;  /* allowed range, e.g. 2.0..8.0 C */
    int debounce;   /* consecutive out-of-range samples before alarm */
    int bad_count;
    int alarm;
} coldchain_t;

void coldchain_init(coldchain_t *c, double lo, double hi, int debounce);
/* Feed one sample. Returns 1 when alarm state changes. */
int coldchain_step(coldchain_t *c, double t);

#endif
