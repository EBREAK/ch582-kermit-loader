#pragma once

#include "config.h"
#include "fifo8.h"

#define GATTS_SPP_SERV_UUID 0x0123
#define GATTS_SPP_D2H_CHR_UUID 0x4567
#define GATTS_SPP_H2D_CHR_UUID 0x89AB

extern struct fifo8 gatts_spp_rxfifo;
extern struct fifo8 gatts_spp_txfifo;

extern void gatts_spp_d2h_send(uint8_t *buf, int len);
extern bStatus_t gatts_spp_d2h_notify_task(uint16_t connHandle);
extern void gatts_spp_init(void);
