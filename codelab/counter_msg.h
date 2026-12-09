#ifndef COUNTER_MSG_H
#define COUNTER_MSG_H
#include <stdint.h>
#include <sys/iomsg.h>

/* Custom message types must sit above _IO_MAX so they don't clash with
 * the read/write/stat messages the resource manager library handles. */
#define COUNTER_ADD (_IO_MAX + 1)

typedef struct {
    uint16_t type;   /* COUNTER_ADD */
    int32_t  amount;
} counter_add_t;

typedef struct {
    int64_t total;   /* value after the add */
} counter_add_reply_t;

#endif
