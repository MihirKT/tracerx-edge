#include <stdio.h>
#include <string.h>
#include "verify.h"

/* shortcut: fixed arrays + linear search, fine for a demo registry of a few
 * thousand packs; move to a hash table or SQLite if the registry grows. */
#define MAX_SERIALS 4096
#define MAX_RECALLS 256

typedef struct { char gtin[15]; char key[21]; } pair_t;

static pair_t reg[MAX_SERIALS], seen[MAX_SERIALS], rec[MAX_RECALLS];
static size_t nreg, nseen, nrec;

static const char *names[] = { "VALID", "DUPLICATE", "EXPIRED", "RECALLED", "UNKNOWN", "BADCODE" };

const char *vstatus_name(vstatus_t s) { return names[s]; }

static int add(pair_t *arr, size_t *n, size_t max, const char *gtin, const char *key)
{
    if (*n >= max || strlen(gtin) > 14 || strlen(key) > 20) return -1;
    strcpy(arr[*n].gtin, gtin);
    strcpy(arr[*n].key, key);
    (*n)++;
    return 0;
}

static int has(const pair_t *arr, size_t n, const char *gtin, const char *key)
{
    for (size_t i = 0; i < n; i++)
        if (!strcmp(arr[i].gtin, gtin) && !strcmp(arr[i].key, key)) return 1;
    return 0;
}

void verify_reset(void) { nreg = nseen = nrec = 0; }
int verify_add_serial(const char *g, const char *s) { return add(reg, &nreg, MAX_SERIALS, g, s); }
int verify_add_recall(const char *g, const char *l) { return add(rec, &nrec, MAX_RECALLS, g, l); }

static int load(const char *path, int (*fn)(const char *, const char *))
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[128], a[32], b[32];
    int rc = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        int n = sscanf(line, "%31s %31s", a, b);
        if (n <= 0) continue; /* blank line */
        if (n != 2 || fn(a, b)) { rc = -1; break; }
    }
    fclose(f);
    return rc;
}

int verify_load(const char *serials_path, const char *recalls_path)
{
    return (load(serials_path, verify_add_serial) || load(recalls_path, verify_add_recall)) ? -1 : 0;
}

vstatus_t verify_check(const gs1_t *g, const char *today)
{
    if (!has(reg, nreg, g->gtin, g->serial)) return V_UNKNOWN;
    if (g->lot[0] && has(rec, nrec, g->gtin, g->lot)) return V_RECALLED;
    if (has(seen, nseen, g->gtin, g->serial)) return V_DUPLICATE;
    if (g->expiry[0]) {
        char e[7];
        memcpy(e, g->expiry, sizeof e);
        if (!strcmp(e + 4, "00")) memcpy(e + 4, "31", 2); /* GS1: day 00 = end of month */
        if (strcmp(e, today) < 0) return V_EXPIRED;
    }
    /* cannot overflow: only registry serials reach here, each at most once */
    add(seen, &nseen, MAX_SERIALS, g->gtin, g->serial);
    return V_VALID;
}
