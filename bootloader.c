#include "bootloader.h"
#include "debug.h"
#include "config.h"
#include "crc.h"

volatile uint32_t next_reboot_time = 0;

void bootloader_task(void)
{
	if ((next_reboot_time != 0) &&
	    (TMOS_GetSystemClock() > next_reboot_time)) {
		debug_puts("REBOOT\r\n");
		while ((R8_UART1_LSR & RB_LSR_TX_ALL_EMP) == 0) {
			__nop();
		}
		PFIC_SystemReset();
		while(1);
	}
}

uint32_t fw_hdr_fw_size_get(uint32_t base)
{
	uint32_t size = 0;
	size = *(uint8_t *)(base + FW_HDR_FW_SIZE + 0);
	size |= (*(uint8_t *)(base + FW_HDR_FW_SIZE + 1)) << 8;
	size |= (*(uint8_t *)(base + FW_HDR_FW_SIZE + 2)) << 16;
	size |= (*(uint8_t *)(base + FW_HDR_FW_SIZE + 3)) << 24;
	return size;
}

uint16_t fw_hdr_crc_get(uint32_t base)
{
	uint32_t size = 0;
	size = fw_hdr_fw_size_get(base);
	if (size > (256 * 1024)) {
		return 0xFFFF;
	}
	uint16_t crc = 0;
	crc = *(uint8_t *)(base + FW_HDR_CRC16_CCITT + 0);
	crc |= (*(uint8_t *)(base + FW_HDR_CRC16_CCITT + 1)) << 8;
	return crc;
}

uint16_t fw_hdr_crc_gen(uint32_t base)
{
	uint16_t crc = 0;
	uint32_t idx = 0;
	uint32_t size = 0;
	size = fw_hdr_fw_size_get(base);
	if (size > (256 * 1024)) {
		return 0x0000;
	}
	while (idx < size) {
		if (idx == FW_HDR_CRC16_CCITT) {
			idx += 4; // SKIP
		}
		crc = crc16_ccitt_byte(crc, *(uint8_t *)(base + idx));
		idx += 1;
	}
	return crc;
}

bool fw_hdr_crc_chk(uint32_t base)
{
	return (fw_hdr_crc_get(base) == fw_hdr_crc_gen(base));
}


