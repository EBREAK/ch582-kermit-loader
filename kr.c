#include "kr.h"
#include "uart.h"
#include "usbdev.h"
#include "gatts_spp.h"
#include "bootloader.h"
#include "crc.h"
#include "config.h"


#include "CH58x_common.h"

#ifndef FLASH_KEY
#define FLASH_KEY "CH582.UART.I2CDEV.SPIDEV.USBDEV.USBHOST.BLECENT.BLEPERI"
#warning "DONT USE DEFAULT FLASH KEY"
#endif

struct kermit_context kctx_iap = KERMIT_INIT(KERMIT_ROLE_RECV);

__aligned(4) uint8_t flash_pbuf[4096]; // BLOCK SIZE
uint16_t flash_pidx = 0;
uint32_t flash_paddr = 0xFFFFFFFF;

void kr_link_send(uint8_t *buf, uint8_t len)
{
	UART1_SendString(buf, len);
	usbdev_acm_send(buf, len);
	usbdev_hid_send(buf, len);
	usbdev_vendor_send(buf, len);
	gatts_spp_d2h_send(buf, len);
}

static void kermit_fhdr_cb(struct kermit_context *kctx)
{
	char *fn;
	int fnlen;
	fn = (char *)&kctx->buf[KERMIT_DATA];
	fnlen = kermit_decode_buf((uint8_t *)fn, kermit_datalen_get(kctx->buf),
				  (uint8_t *)fn);
	fn[fnlen] = '\0';
	memset(flash_pbuf, 0x00, sizeof(flash_pbuf));
	flash_paddr = APP1_BASE;
	flash_pidx = 0;
	kermit_ack(kctx, kctx->lseqn);
	kctx->lseqn = (kctx->lseqn + 1) & KERMIT_SEQ_MASK;
	return;
}

void aes_key_regenerate(char *str, uint32_t seed0, uint16_t seed1, uint8_t *out)
{
	unsigned ki, si;
	uint8_t *aes_key = out;
#warning DONT USE DEFAULT AES KEY GENERATE CODE
	//debug_puts("AES KEY: ");
	for (ki = 0; ki < 16; ki++) {
		aes_key[ki] = ((seed0 / 4096) + seed1);
		for (si = 0; si < strlen(FLASH_KEY); si++) {
			aes_key[ki] = crc16_ccitt_byte(
				aes_key[ki], str[(si + ki) % strlen(str)]);
		}
		//debug_puthex(aes_key[ki]);
	}
	//debug_cr();
}

bool iap_flash_commit(void)
{
	uint8_t aes_key[16];
	uint8_t aes_buf[16];
	if ((flash_paddr + sizeof(flash_pbuf)) > (APP1_BASE + APP1_SIZE)) {
		goto error;
	}

	uint16_t idx;
	idx = 0;
	while (idx < 4096) {
		if ((idx % 2048) == 0) {
			aes_key_regenerate(FLASH_KEY, (flash_paddr / 4096), idx,
					   aes_key);
		}
		LL_Decrypt(aes_key, &flash_pbuf[idx], &aes_buf[0]);
		memcpy(&flash_pbuf[idx], &aes_buf[0], 16);
		idx += 16;
	}
	if (memcmp((void *)flash_paddr, flash_pbuf, sizeof(flash_pbuf)) == 0) {
		// SKIP FLASH CONTENT IS SAME
		goto done;
	}
	if (FLASH_ROM_ERASE(flash_paddr, sizeof(flash_pbuf)) != SUCCESS) {
		goto error;
	}
	if (FLASH_ROM_WRITE(flash_paddr, flash_pbuf, sizeof(flash_pbuf)) !=
	    SUCCESS) {
		goto error;
	}
	if (memcmp((void *)flash_paddr, flash_pbuf, sizeof(flash_pbuf)) != 0) {
		goto error;
	}
done:
	memset(aes_key, 0x00, sizeof(aes_key));
	memset(flash_pbuf, 0x00, sizeof(flash_pbuf));
	flash_paddr += sizeof(flash_pbuf);
	flash_pidx = 0;
	return true;
error:
	memset(aes_key, 0x00, sizeof(aes_key));
	memset(flash_pbuf, 0x00, sizeof(flash_pbuf));
	return false;
}

bool iap_flash_write(uint8_t c)
{
	if (flash_pidx >= sizeof(flash_pbuf)) {
		if (iap_flash_commit() == false) {
			return false;
		}
	}
	flash_pbuf[flash_pidx] = c;
	flash_pidx += 1;
	return true;
}

static void kermit_data_cb(struct kermit_context *kctx)
{
	uint8_t *wbuf;
	uint8_t idx, len;
	int ret;
	wbuf = &kctx->buf[KERMIT_DATA];
	len = kermit_decode_buf(wbuf, kermit_datalen_get(kctx->buf), wbuf);
	idx = 0;
	while (idx < len) {
		if (iap_flash_write(wbuf[idx]) == false) {
			kermit_error(kctx, "FLASH WRITE FAILED");
			return;
		}
		idx += 1;
	}
	kermit_ack(kctx, kctx->lseqn);
	kctx->lseqn = (kctx->lseqn + 1) & KERMIT_SEQ_MASK;
	return;
}

static void kermit_eof_cb(struct kermit_context *kctx)
{
	if (flash_pidx != 0) {
		if (iap_flash_commit() == false) {
			kermit_error(kctx, "FLASH WRITE FAILED");
			return;
		}
	}
	if (fw_hdr_crc_chk(APP1_BASE) == false) {
		kermit_error(kctx, "CRC CHECK FAILED");
		return;
	}

	kermit_ack(kctx, kctx->lseqn);
	kctx->lseqn = (kctx->lseqn + 1) & KERMIT_SEQ_MASK;
	return;
}

static void kermit_break_cb(struct kermit_context *kctx)
{
	kermit_ack(kctx, kctx->lseqn);
	next_reboot_time = TMOS_GetSystemClock() + (3600);
	return;
}

static void kermit_error_cb(struct kermit_context *kctx)
{
	char *msg;
	int msglen;
	msg = (char *)&kctx->buf[KERMIT_DATA];
	msglen = kermit_decode_buf(
		(uint8_t *)msg, kermit_datalen_get(kctx->buf), (uint8_t *)msg);
	msg[msglen] = '\0';
	debug_puts("KERMIT ERROR: ");
	debug_puts(msg);
	debug_cr();
	return;
}

void kr_init(void)
{
	struct kermit_context *kctx = &kctx_iap;
	kctx->link_send = kr_link_send;
	kctx->fhdr_cb = kermit_fhdr_cb;
	kctx->data_cb = kermit_data_cb;
	kctx->eof_cb = kermit_eof_cb;
	kctx->break_cb = kermit_break_cb;
	kctx->error_cb = kermit_error_cb;
}
