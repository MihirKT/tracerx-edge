#include <ctype.h>
#include <string.h>
#include "gs1.h"

#define GS '\x1d'

static int all_digits(const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (!isdigit((unsigned char)s[i])) return 0;
    return 1;
}

int gs1_gtin_valid(const char *g)
{
    if (strlen(g) != 14 || !all_digits(g, 14)) return 0;
    int sum = 0;
    for (int i = 0; i < 13; i++)
        sum += (g[i] - '0') * (i % 2 == 0 ? 3 : 1);
    return (10 - sum % 10) % 10 == g[13] - '0';
}

static int put(gs1_t *o, const char *ai, const char *v, size_t n)
{
    char *dst;
    size_t max;
    if (!strcmp(ai, "01")) {
        if (n != 14 || !all_digits(v, n)) return -1;
        dst = o->gtin; max = 14;
    } else if (!strcmp(ai, "17")) {
        if (n != 6 || !all_digits(v, n)) return -1;
        dst = o->expiry; max = 6;
    } else if (!strcmp(ai, "10")) {
        dst = o->lot; max = 20;
    } else if (!strcmp(ai, "21")) {
        dst = o->serial; max = 20;
    } else {
        return -1; /* AI outside the pharma subset */
    }
    if (n == 0 || n > max) return -1;
    memcpy(dst, v, n);
    dst[n] = '\0';
    return 0;
}

int gs1_parse(const char *in, gs1_t *out)
{
    const char *p = in;
    memset(out, 0, sizeof *out);
    if (!strncmp(p, "]d2", 3)) p += 3;

    if (*p == '(') {
        while (*p) {
            const char *c = strchr(p, ')');
            if (*p != '(' || !c || c - p != 3) return GS1_EPARSE;
            char ai[3] = { p[1], p[2], '\0' };
            const char *v = c + 1;
            size_t n = strcspn(v, "(");
            if (put(out, ai, v, n)) return GS1_EPARSE;
            p = v + n;
        }
    } else {
        while (*p) {
            if (!isdigit((unsigned char)p[0]) || !isdigit((unsigned char)p[1]))
                return GS1_EPARSE;
            char ai[3] = { p[0], p[1], '\0' };
            p += 2;
            size_t avail = strlen(p), n;
            if (!strcmp(ai, "01")) n = 14;
            else if (!strcmp(ai, "17")) n = 6;
            else n = strcspn(p, "\x1d");
            if (n > avail || put(out, ai, p, n)) return GS1_EPARSE;
            p += n;
            if (*p == GS) p++;
        }
    }

    if (!out->gtin[0] || !out->serial[0]) return GS1_EPARSE;
    return gs1_gtin_valid(out->gtin) ? GS1_OK : GS1_ECHECK;
}
