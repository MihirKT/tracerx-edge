#ifndef TRX_MSG_H
#define TRX_MSG_H

/* Messages scand/tempd MsgSend() to tracerxd over their /dev/tracerx fd.
 * Types sit above _IO_MAX so the resource manager routes them to message_attach(). */
#include <stdint.h>
#include <sys/iomsg.h>

#define TRX_MSG_SCAN (_IO_MAX + 1)
#define TRX_MSG_TEMP (_IO_MAX + 2)

typedef struct {
    uint16_t type;   /* TRX_MSG_SCAN */
    uint16_t status; /* vstatus_t */
    char gtin[15];
    char serial[21];
} trx_scan_msg_t;

typedef struct {
    uint16_t type;   /* TRX_MSG_TEMP */
    uint16_t alarm;
    double c;
} trx_temp_msg_t;

#endif
