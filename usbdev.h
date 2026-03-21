#pragma once

#include "CH58x_common.h"
#include "fifo8.h"

extern struct fifo8 usbdev_acm_rxfifo;
extern struct fifo8 usbdev_acm_txfifo;

extern void usbdev_init(void);
extern void usbdev_task(void);
extern void usbdev_acm_send(uint8_t *buf, int len);

