#include "config.h"
#include "HAL.h"
#include "debug.h"
#include "bootloader.h"
#include "uart.h"
#include "usbdev.h"
#include "kermit.h"
#include "bleperi.h"
#include "kr.h"

__attribute__((aligned(4))) uint32_t MEM_BUF[BLE_MEMHEAP_SIZE / 4];

__HIGH_CODE
__attribute__((noinline))
void Main_Circulation()
{
	while (1) {
		TMOS_SystemProcess();
		uart_task();
		usbdev_task();
		bootloader_task();
	}
}

int main(void)
{
#if (defined(DCDC_ENABLE)) && (DCDC_ENABLE == TRUE)
	PWR_DCDCCfg(ENABLE);
#endif
	SetSysClock(CLK_SOURCE_PLL_60MHz);
#if (defined(HAL_SLEEP)) && (HAL_SLEEP == TRUE)
	GPIOA_ModeCfg(GPIO_Pin_All, GPIO_ModeIN_PU);
	GPIOB_ModeCfg(GPIO_Pin_All, GPIO_ModeIN_PU);
#endif
	GPIOA_SetBits(bTXD1);
	GPIOA_ModeCfg(bTXD1, GPIO_ModeOut_PP_5mA);
	UART1_DefInit();
	GPIOB_ModeCfg(GPIO_Pin_18, GPIO_ModeIN_PU);
	debug_puts("APP1 FW SIZE: ");
	debug_puthex(fw_hdr_fw_size_get(APP1_BASE));
	debug_cr();
	debug_puts("APP1 FW CRC: ");
	debug_puthex(fw_hdr_crc_get(APP1_BASE));
	debug_putc(' ');
	debug_puthex(fw_hdr_crc_gen(APP1_BASE));
	debug_cr();
	uint32_t boot_btn = 0;
	int i = 0;
	while (i < 32) {
		i += 1;
		boot_btn <<= 1;
		boot_btn |= !!(GPIOB_ReadPortPin(GPIO_Pin_18));
		DelayMs(1);
	}
	debug_puts("BOOT BTN: ");
	debug_puthex(boot_btn);
	debug_cr();
	if (boot_btn == 0) {
		debug_puts("BOOT BTN IS PRESSED\r\n");
		goto iap;
	}
	if ((fw_hdr_fw_size_get(APP1_BASE) > APP1_SIZE) ||
	    (fw_hdr_fw_size_get(APP1_BASE) == 0)) {
		debug_puts("APP1 INVALID FW SIZE\r\n");
		goto iap;
	}
	if (fw_hdr_crc_chk(APP1_BASE) == false) {
		debug_puts("APP1 INVALID CRC\r\n");
		goto iap;
	}
	int (*app)(void);
	app = (void *)APP1_BASE;
	return app();
iap:
	CH58X_BLEInit();
	debug_puts((char *)VER_LIB);
	debug_cr();
	HAL_Init();
	GAPRole_PeripheralInit();
	bleperi_init();
	debug_puts("CH582 KERMIT BOOTLOADER\r\n");
	//kermit_selftest(); // REQUIRE A LOT OF FLASH
	uart_init();
	debug_puts("UART INIT OK\r\n");
	usbdev_init();
	debug_puts("USBDEV INIT OK\r\n");
	kr_init();
	debug_puts("KERMIT RECV READY\r\n");
	Main_Circulation();
}
