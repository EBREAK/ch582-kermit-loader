#pragma once

#include <stdint.h>
#include <stdbool.h>

#define FW_HDR_FW_SIZE 0x00000004
#define FW_HDR_CRC16_CCITT 0x00000008

#define APP1_BASE (32 * 1024)
#define APP1_SIZE (96 * 1024)

extern volatile uint32_t next_reboot_time;
extern void bootloader_task(void);
extern uint16_t fw_hdr_crc_get(uint32_t base);
extern uint32_t fw_hdr_fw_size_get(uint32_t base);
extern uint16_t fw_hdr_crc_gen(uint32_t base);
extern bool fw_hdr_crc_chk(uint32_t base);
