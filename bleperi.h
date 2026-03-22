#pragma once

#include "config.h"

#define BLEPERI_EVT_START (1 << 0)
#define BLEPERI_EVT_KERMIT (1 << 1)

extern uint16_t bleperi_connhandle;
extern uint16_t bleperi_mtu;

extern void bleperi_init(void);
