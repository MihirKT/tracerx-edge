#ifndef HAL_H
#define HAL_H

#include <stddef.h>

/* Hardware boundary. hal_sim.c = QEMU/host. A Pi 5 port only needs a hal_pi.c:
 * USB HID 2D scanner, I2C SHT31/BME280, GPIO LED + buzzer. */

int hal_scan_line(char *buf, size_t n); /* blocking; 0 ok, -1 end of input */
int hal_temp_c(double *t);              /* 0 ok, -1 sensor fault */
void hal_alarm(int on);                 /* LED + buzzer */

#endif
