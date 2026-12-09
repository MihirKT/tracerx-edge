#include "coldchain.h"

void coldchain_init(coldchain_t *c, double lo, double hi, int debounce)
{
    c->lo = lo; c->hi = hi; c->debounce = debounce;
    c->bad_count = 0; c->alarm = 0;
}

int coldchain_step(coldchain_t *c, double t)
{
    if (t < c->lo || t > c->hi) {
        c->bad_count++;
        if (!c->alarm && c->bad_count >= c->debounce) { c->alarm = 1; return 1; }
        return 0;
    }
    c->bad_count = 0;
    if (c->alarm) { c->alarm = 0; return 1; }
    return 0;
}
