#ifndef VERIFY_H
#define VERIFY_H

#include "gs1.h"

typedef enum { V_VALID, V_DUPLICATE, V_EXPIRED, V_RECALLED, V_UNKNOWN, V_BADCODE } vstatus_t;

const char *vstatus_name(vstatus_t s);

/* Files: one "GTIN SERIAL" / "GTIN LOT" pair per line, '#' comments. */
int verify_load(const char *serials_path, const char *recalls_path);
int verify_add_serial(const char *gtin, const char *serial);
int verify_add_recall(const char *gtin, const char *lot);
void verify_reset(void);

/* today: "YYMMDD". Marks the pack as seen when VALID. */
vstatus_t verify_check(const gs1_t *g, const char *today);

#endif
