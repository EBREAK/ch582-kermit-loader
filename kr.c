#include "kr.h"
#include "uart.h"

#include "CH58x_common.h"

struct kermit_context kctx_iap = KERMIT_INIT(KERMIT_ROLE_RECV);

void kr_link_send(uint8_t *buf, uint8_t len)
{
	UART1_SendString(buf, len);
}

void kr_init(void)
{
	struct kermit_context *kctx = &kctx_iap;
	kctx->link_send = kr_link_send;
}
