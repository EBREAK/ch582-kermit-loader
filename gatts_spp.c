#include "gatts_spp.h"
#include "bleperi.h"
#include "debug.h"

const uint8_t spp_ServUUID[ATT_BT_UUID_SIZE] = {
	LO_UINT16(GATTS_SPP_SERV_UUID), HI_UINT16(GATTS_SPP_SERV_UUID)
};

const uint8_t spp_d2h_ChrUUID[ATT_BT_UUID_SIZE] = {
	LO_UINT16(GATTS_SPP_D2H_CHR_UUID), HI_UINT16(GATTS_SPP_D2H_CHR_UUID)
};

const uint8_t spp_h2d_ChrUUID[ATT_BT_UUID_SIZE] = {
	LO_UINT16(GATTS_SPP_H2D_CHR_UUID), HI_UINT16(GATTS_SPP_H2D_CHR_UUID)
};

static const gattAttrType_t spp_Service = { ATT_BT_UUID_SIZE, spp_ServUUID };

static gattCharCfg_t spp_d2h_chr_config[PERIPHERAL_MAX_CONNECTION];
static uint8_t spp_d2h_chr_prop = GATT_PROP_NOTIFY;
static uint8_t spp_h2d_chr_prop = GATT_PROP_WRITE_NO_RSP;

#define GATTS_SPP_D2H_NOTIY_HANDLE_POS 2

static gattAttribute_t spp_AttrTbl[] = {
	{
		{ ATT_BT_UUID_SIZE, primaryServiceUUID }, /* type */
		GATT_PERMIT_READ, /* permissions */
		0, /* handle */
		(uint8_t *)&spp_Service /* pValue */
	},

	{ { ATT_BT_UUID_SIZE, characterUUID },
	  GATT_PERMIT_READ,
	  0,
	  &spp_d2h_chr_prop },

	{ { ATT_BT_UUID_SIZE, spp_d2h_ChrUUID },
	  GATT_PERMIT_READ | GATT_PERMIT_WRITE,
	  0,
	  NULL },

	{ { ATT_BT_UUID_SIZE, clientCharCfgUUID },
	  GATT_PERMIT_READ | GATT_PERMIT_WRITE,
	  0,
	  (uint8_t *)spp_d2h_chr_config },
	{ { ATT_BT_UUID_SIZE, characterUUID },
	  GATT_PERMIT_READ,
	  0,
	  &spp_h2d_chr_prop },

	{ { ATT_BT_UUID_SIZE, spp_h2d_ChrUUID },
	  GATT_PERMIT_READ | GATT_PERMIT_WRITE,
	  0,
	  NULL },
};

static bStatus_t spp_ReadAttrCB(uint16_t connHandle, gattAttribute_t *pAttr,
				uint8_t *pValue, uint16_t *pLen,
				uint16_t offset, uint16_t maxLen,
				uint8_t method)
{
	return SUCCESS;
}

__aligned(4) uint8_t gatts_spp_rxfifo_buf[1024];
struct fifo8 gatts_spp_rxfifo = {
	.buf = &gatts_spp_rxfifo_buf[0],
	.mask = 1024 - 1,
	.head = 0,
	.tail = 0,
};

__aligned(4) uint8_t gatts_spp_txfifo_buf[256];
struct fifo8 gatts_spp_txfifo = {
	.buf = &gatts_spp_txfifo_buf[0],
	.mask = 256 - 1,
	.head = 0,
	.tail = 0,
};

static bStatus_t gatts_spp_h2d_chr_write_handle(uint16_t connHandle,
						gattAttribute_t *pAttr,
						uint8_t *pValue, uint16_t len,
						uint16_t offset, uint8_t method)
{
	int idx;
	idx = 0;
	while (idx < len) {
		if (fifo8_push(&gatts_spp_rxfifo, pValue[idx]) == false) {
			return ATT_ERR_INSUFFICIENT_RESOURCES;
		}
		idx += 1;
	}
	return SUCCESS;
}

static bStatus_t spp_WriteAttrCB(uint16_t connHandle, gattAttribute_t *pAttr,
				 uint8_t *pValue, uint16_t len, uint16_t offset,
				 uint8_t method)
{
	// If attribute permissions require authorization to write, return error
	if(gattPermitAuthorWrite(pAttr->permissions))
	{
		// Insufficient authorization
		return (ATT_ERR_INSUFFICIENT_AUTHOR);
	}
	if (pAttr->type.len != ATT_BT_UUID_SIZE) {
		// 128BIT UUID
		return ATT_ERR_INVALID_HANDLE;
	}
	switch (BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1])) {
	case GATTS_SPP_H2D_CHR_UUID:
		return gatts_spp_h2d_chr_write_handle(connHandle, pAttr, pValue,
						      len, offset, method);
	case GATT_CLIENT_CHAR_CFG_UUID:
		return GATTServApp_ProcessCCCWriteReq(connHandle, pAttr, pValue,
						      len, offset,
						      GATT_CLIENT_CFG_NOTIFY);
	default:
		return ATT_ERR_ATTR_NOT_FOUND;
	}
	return SUCCESS;
}

gattServiceCBs_t spp_CBs = {
	spp_ReadAttrCB, // Read callback function pointer
	spp_WriteAttrCB, // Write callback function pointer
	NULL // Authorization callback function pointer
};

void gatts_spp_init(void)
{
	fifo8_reset(&gatts_spp_rxfifo);
	fifo8_reset(&gatts_spp_txfifo);
	// Initialize Client Characteristic Configuration attributes
	GATTServApp_InitCharCfg(INVALID_CONNHANDLE, spp_d2h_chr_config);

	if (GATTServApp_RegisterService(
		    spp_AttrTbl, GATT_NUM_ATTRS(spp_AttrTbl),
		    GATT_MAX_ENCRYPT_KEY_SIZE, &spp_CBs) != SUCCESS) {
		debug_puts("GATTS SPP INIT FAIL\r\n");
	}
}

bStatus_t gatts_spp_d2h_notify_task(uint16_t connHandle)
{
	uint16_t cfg_value = GATTServApp_ReadCharCfg(connHandle, spp_d2h_chr_config);
	if ((cfg_value & GATT_CLIENT_CFG_NOTIFY) == 0) {
		return bleIncorrectMode;
	}
	int len;
	len = MIN(fifo8_num_used(&gatts_spp_txfifo), (uint16_t)(bleperi_mtu - 3));
	if (len == 0) {
		return bleIncorrectMode;
	}
	attHandleValueNoti_t noti;
	bzero(&noti, sizeof(noti));
	noti.len = len;
	noti.pValue = GATT_bm_alloc(connHandle, ATT_HANDLE_VALUE_NOTI, noti.len,
				    NULL, 0);
	if (noti.pValue == NULL) {
		return bleIncorrectMode;
	}
	int idx = 0;
	while (idx < len) {
		fifo8_pop(&gatts_spp_txfifo, &noti.pValue[idx]);
		idx += 1;
	}
	noti.handle = spp_AttrTbl[GATTS_SPP_D2H_NOTIY_HANDLE_POS].handle;
	if (GATT_Notification(connHandle, &noti, FALSE) != SUCCESS) {
		GATT_bm_free((gattMsg_t *)&noti, ATT_HANDLE_VALUE_NOTI);
		return bleIncorrectMode;
	}
	return SUCCESS;
}

void gatts_spp_d2h_send(uint8_t *buf, int len)
{
	int idx = 0;
	while (idx < len) {
		if (fifo8_push(&gatts_spp_txfifo, buf[idx]) == false) {
			break;
		}
		idx += 1;
	}
}
