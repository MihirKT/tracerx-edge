#include "notify.h"

#ifdef __QNX__
#define _QNX_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/neutrino.h>
#include "trx_msg.h"

static int coid = -1; /* on QNX an fd is a connection id: MsgSend() goes straight to tracerxd */

void notify_init(void)
{
    coid = open("/dev/tracerx", O_RDWR);
    if (coid == -1) perror("notify: /dev/tracerx not available, running standalone");
}

void notify_scan(int status, const char *gtin, const char *serial)
{
    if (coid == -1) return;
    trx_scan_msg_t m = { .type = TRX_MSG_SCAN, .status = (uint16_t)status };
    strncpy(m.gtin, gtin, sizeof m.gtin - 1);
    strncpy(m.serial, serial, sizeof m.serial - 1);
    if (MsgSend(coid, &m, sizeof m, NULL, 0) == -1) perror("notify: MsgSend scan");
}

void notify_temp(double c, int alarm)
{
    if (coid == -1) return;
    trx_temp_msg_t m = { .type = TRX_MSG_TEMP, .alarm = (uint16_t)alarm, .c = c };
    if (MsgSend(coid, &m, sizeof m, NULL, 0) == -1) perror("notify: MsgSend temp");
}

#else

void notify_init(void) {}
void notify_scan(int status, const char *gtin, const char *serial) { (void)status; (void)gtin; (void)serial; }
void notify_temp(double c, int alarm) { (void)c; (void)alarm; }

#endif
