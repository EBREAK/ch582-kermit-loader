#pragma once

#include <stdint.h>

extern uint16_t const crc16_ccitt_table[256];

static inline uint16_t crc16_ccitt_byte(uint16_t crc, const uint16_t c)
{
	return (crc >> 8) ^ crc16_ccitt_table[(crc ^ c) & 0xff];
}
