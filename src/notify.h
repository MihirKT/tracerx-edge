#ifndef NOTIFY_H
#define NOTIFY_H

/* Push events to tracerxd (/dev/tracerx) via QNX message passing.
 * No-op on non-QNX hosts or when tracerxd is not running. */
void notify_init(void);
void notify_scan(int status, const char *gtin, const char *serial);
void notify_temp(double c, int alarm);

#endif
