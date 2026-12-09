#ifndef GS1_H
#define GS1_H

/* Parsed GS1 DataMatrix element string (pharma subset: 01, 17, 10, 21). */
typedef struct {
    char gtin[15];   /* AI 01, 14 digits */
    char expiry[7];  /* AI 17, YYMMDD */
    char lot[21];    /* AI 10, up to 20 chars */
    char serial[21]; /* AI 21, up to 20 chars */
} gs1_t;

enum { GS1_OK = 0, GS1_EPARSE = -1, GS1_ECHECK = -2 };

/* Accepts raw scanner form ("]d2" optional, GS = 0x1D between variable fields)
 * or human-readable "(01)...(17)...(10)...(21)..." form.
 * Requires GTIN + serial; GTIN check digit must be valid. */
int gs1_parse(const char *in, gs1_t *out);
int gs1_gtin_valid(const char *gtin14);

#endif
