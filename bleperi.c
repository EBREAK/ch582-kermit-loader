#include "bleperi.h"
#include "debug.h"
#include "kermit.h"
#include "kr.h"
#include "gatts_spp.h"

uint8_t bleperi_taskid;
uint16_t bleperi_mtu = ATT_MTU_SIZE;
uint16_t bleperi_connhandle = GAP_CONNHANDLE_INIT;

static void peripheralStateNotificationCB(gapRole_States_t newState,
					  gapRoleEvent_t *pEvent);
static void peripheralParamUpdateCB(uint16_t connHandle, uint16_t connInterval,
				    uint16_t connSlaveLatency,
				    uint16_t connTimeout);
static void peripheralRssiCB(uint16_t connHandle, int8_t rssi);

static void peripheralParamUpdateCB(uint16_t connHandle, uint16_t connInterval,
				    uint16_t connSlaveLatency,
				    uint16_t connTimeout)
{
	if (connHandle == bleperi_connhandle) {
		debug_puts("BLEPERI CONN PARAM UPDATED CONNHANDLE ");
		debug_puthex(connHandle);
		debug_puts("CONN ITVL ");
		debug_puthex(connInterval);
		debug_cr();
	}
}

static void peripheralRssiCB(uint16_t connHandle, int8_t rssi)
{
}

// GAP Role Callbacks
static gapRolesCBs_t Peripheral_PeripheralCBs = {
	peripheralStateNotificationCB, // Profile State Change Callbacks
	peripheralRssiCB, // When a valid RSSI is read from controller (not used by application)
	peripheralParamUpdateCB
};

// GAP Bond Manager Callbacks
static gapBondCBs_t Peripheral_BondMgrCBs = {
	NULL, // Passcode callback (not used by application)
	NULL, // Pairing / Bonding state Callback (not used by application)
	NULL // oob callback
};

void bleperi_peer_disconnected_cb(gapRoleEvent_t *pEvent)
{
	gapTerminateLinkEvent_t *event = (gapTerminateLinkEvent_t *)pEvent;

	debug_puts("BLEPERI PEER DISCONNECTED REASON ");
	debug_puthex(pEvent->linkTerminate.reason);
	debug_cr();

	if (event->connectionHandle == bleperi_connhandle) {
		bleperi_mtu = ATT_MTU_SIZE;
		bleperi_connhandle = GAP_CONNHANDLE_INIT;

		tmos_stop_task(bleperi_taskid, BLEPERI_EVT_KERMIT);
		// Restart advertising
		{
			uint8_t advertising_enable = TRUE;
			GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED,
					     sizeof(uint8_t),
					     &advertising_enable);
		}
	}
}

void bleperi_peer_connected_cb(gapRoleEvent_t *pEvent)
{
	gapEstLinkReqEvent_t *event = (gapEstLinkReqEvent_t *)pEvent;

	// See if already connected
	if (bleperi_connhandle != GAP_CONNHANDLE_INIT) {
		GAPRole_TerminateLink(pEvent->linkCmpl.connectionHandle);
		debug_puts("BLEPERI CONNECTION MAX\r\n");
	} else {
		bleperi_connhandle = event->connectionHandle;
		bleperi_mtu = ATT_MTU_SIZE;
		debug_puts("BLEPERI PEER CONNECTED CONNHANDLE ");
		debug_puthex(bleperi_connhandle);
		debug_puts(" CONN ITVL ");
		debug_puthex(event->connInterval);
		debug_cr();
		tmos_start_task(bleperi_taskid, BLEPERI_EVT_KERMIT, 100);
	}
}

/*********************************************************************
 * @fn      peripheralStateNotificationCB
 *
 * @brief   Notification from the profile of a state change.
 *
 * @param   newState - new state
 *
 * @return  none
 */
static void peripheralStateNotificationCB(gapRole_States_t newState,
					  gapRoleEvent_t *pEvent)
{
	switch (newState & GAPROLE_STATE_ADV_MASK) {
	case GAPROLE_STARTED:
		PRINT("BLEPERI STARTED\n");
		break;
	case GAPROLE_ADVERTISING:
		if (pEvent->gap.opcode == GAP_LINK_TERMINATED_EVENT) {
			bleperi_peer_disconnected_cb(pEvent);

			debug_puts("BLEPERI ADVERTISING\r\n");
		} else if (pEvent->gap.opcode ==
			   GAP_MAKE_DISCOVERABLE_DONE_EVENT) {
			debug_puts("BLEPERI ADVERTISING\r\n");
		}
		break;
	case GAPROLE_CONNECTED:
		if (pEvent->gap.opcode == GAP_LINK_ESTABLISHED_EVENT) {
			bleperi_peer_connected_cb(pEvent);
		}
		break;
	case GAPROLE_WAITING:
		if (pEvent->gap.opcode == GAP_END_DISCOVERABLE_DONE_EVENT) {
			debug_puts("BLEPERI WAIT FOR ADVERTISING\r\n");
		} else if (pEvent->gap.opcode == GAP_LINK_TERMINATED_EVENT) {
			bleperi_peer_disconnected_cb(pEvent);
		} else if (pEvent->gap.opcode == GAP_LINK_ESTABLISHED_EVENT) {
			if (pEvent->gap.hdr.status != SUCCESS) {
				debug_puts("BLEPERI WAIT FOR ADVERTINSING\r\n");
			} else {
				debug_puts(
					"BLEPERI LINK ESTABLISHED ERROR\r\n");
			}
		} else {
			debug_puts("BLEPERI GAP ROLE WAITING ERROR ");
			debug_puthex(pEvent->gap.opcode);
			debug_cr();
		}
		break;
	case GAPROLE_ERROR:
		debug_puts("BLEPERI GAP ROLE ERROR\r\n");
		break;
	default:
		debug_puts("BLEPERI GAP ROLE UNHANDLE STATE ");
		debug_puthex(newState & GAPROLE_STATE_ADV_MASK);
		debug_cr();
		break;
	}
}

static void Peripheral_ProcessGAPMsg(gapRoleEvent_t *pEvent)
{
	switch (pEvent->gap.opcode) {
	case GAP_SCAN_REQUEST_EVENT:
		break;

	case GAP_PHY_UPDATE_EVENT:
		debug_puts("BLEPERI PHY UPDATE");
		debug_puts(" RX ");
		debug_puthex(pEvent->linkPhyUpdate.connRxPHYS);
		debug_puts(" TX ");
		debug_puthex(pEvent->linkPhyUpdate.connTxPHYS);
		debug_cr();
		break;

	default:
		break;
	}
}

static void Peripheral_ProcessTMOSMsg(tmos_event_hdr_t *pMsg)
{
	switch (pMsg->event) {
	case GAP_MSG_EVENT: {
		Peripheral_ProcessGAPMsg((gapRoleEvent_t *)pMsg);
		break;
	}

	case GATT_MSG_EVENT: {
		gattMsgEvent_t *pMsgEvent;

		pMsgEvent = (gattMsgEvent_t *)pMsg;
		if (pMsgEvent->method == ATT_MTU_UPDATED_EVENT) {
			bleperi_mtu = pMsgEvent->msg.exchangeMTUReq.clientRxMTU;
			debug_puts("BLEPERI MTU EXCHANGE: ");
			debug_puthex(bleperi_mtu);
			debug_cr();
		}
		break;
	}

	default:
		break;
	}
}

uint16_t Peripheral_ProcessEvent(uint8_t task_id, uint16_t events)
{
	if (events & SYS_EVENT_MSG) {
		uint8_t *pMsg;

		if ((pMsg = tmos_msg_receive(bleperi_taskid)) != NULL) {
			Peripheral_ProcessTMOSMsg((tmos_event_hdr_t *)pMsg);
			// Release the TMOS message
			tmos_msg_deallocate(pMsg);
		}
		// return unprocessed events
		return (events ^ SYS_EVENT_MSG);
	}
	if (events & BLEPERI_EVT_START) {
		// Start the Device
		GAPRole_PeripheralStartDevice(bleperi_taskid,
					      &Peripheral_BondMgrCBs,
					      &Peripheral_PeripheralCBs);
		return (events ^ BLEPERI_EVT_START);
	}
	if (events & BLEPERI_EVT_KERMIT) {
		uint8_t c;
		uint32_t count = 0;
		while (fifo8_pop(&gatts_spp_rxfifo, &c)) {
			kermit_handle_char(&kctx_iap, c);
			kermit_handle_rxpkt(&kctx_iap);
			count++;
		}
		if (count != 0) {
			tmos_start_task(bleperi_taskid, BLEPERI_EVT_KERMIT, 1);
		} else {
			tmos_start_task(bleperi_taskid, BLEPERI_EVT_KERMIT, 20);
		}
		return (events ^ BLEPERI_EVT_KERMIT);
	}

	return 0;
}

// GAP - SCAN RSP data (max size = 31 bytes)
static uint8_t scanRspData[] = {
	// complete name
	0x14, // length of this data
	GAP_ADTYPE_LOCAL_NAME_COMPLETE,
	'C',
	'H',
	'5',
	'8',
	'2',
	' ',
	'K',
	'E',
	'R',
	'M',
	'I',
	'T',
	' ',
	'L',
	'O',
	'A',
	'D',
	'E',
	'R',
};

// GAP - Advertisement data (max size = 31 bytes, though this is
// best kept short to conserve power while advertising)
static uint8_t advertData[] = {
	// Flags; this sets the device to use limited discoverable
	// mode (advertises for 30 seconds at a time) instead of general
	// discoverable mode (advertises indefinitely)
	0x02, // length of this data
	GAP_ADTYPE_FLAGS,
	GAP_ADTYPE_FLAGS_GENERAL | GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED,
};

// GAP GATT Attributes
static uint8_t attDeviceName[GAP_DEVICE_NAME_LEN] = "CH582 KERMIT LOADER";

static void peripheralConnectEventCB( uint32_t timeUs )
{
	while (gatts_spp_d2h_notify_task(bleperi_connhandle) == 0);
}

void bleperi_init(void)
{
	bleperi_taskid = TMOS_ProcessEventRegister(Peripheral_ProcessEvent);
	// Setup the GAP Peripheral Role Profile
	{
		uint8_t initial_advertising_enable = TRUE;
		uint16_t desired_min_interval = 6; // 6 * 1.25 = 7.5ms
		uint16_t desired_max_interval = 3200; // 3200 * 1.25 = 4000ms

		// Set the GAP Role Parameters
		GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(uint8_t),
				     &initial_advertising_enable);
		GAPRole_SetParameter(GAPROLE_SCAN_RSP_DATA, sizeof(scanRspData),
				     scanRspData);
		GAPRole_SetParameter(GAPROLE_ADVERT_DATA, sizeof(advertData),
				     advertData);
		GAPRole_SetParameter(GAPROLE_MIN_CONN_INTERVAL,
				     sizeof(uint16_t), &desired_min_interval);
		GAPRole_SetParameter(GAPROLE_MAX_CONN_INTERVAL,
				     sizeof(uint16_t), &desired_max_interval);
	}

	{
		uint16_t advInt_min = 40;
		uint16_t advInt_max = 80;

		// Set advertising interval
		GAP_SetParamValue(TGAP_DISC_ADV_INT_MIN, advInt_min);
		GAP_SetParamValue(TGAP_DISC_ADV_INT_MAX, advInt_max);

		// Enable scan req notify
		GAP_SetParamValue(TGAP_ADV_SCAN_REQ_NOTIFY, ENABLE);
	}

	// Setup the GAP Bond Manager
	{
		uint32_t passkey = 0; // passkey "000000"
		uint8_t pairMode = GAPBOND_PAIRING_MODE_WAIT_FOR_REQ;
		uint8_t mitm = TRUE;
		uint8_t bonding = TRUE;
		uint8_t ioCap = GAPBOND_IO_CAP_NO_INPUT_NO_OUTPUT;
		GAPBondMgr_SetParameter(GAPBOND_PERI_DEFAULT_PASSCODE,
					sizeof(uint32_t), &passkey);
		GAPBondMgr_SetParameter(GAPBOND_PERI_PAIRING_MODE,
					sizeof(uint8_t), &pairMode);
		GAPBondMgr_SetParameter(GAPBOND_PERI_MITM_PROTECTION,
					sizeof(uint8_t), &mitm);
		GAPBondMgr_SetParameter(GAPBOND_PERI_IO_CAPABILITIES,
					sizeof(uint8_t), &ioCap);
		GAPBondMgr_SetParameter(GAPBOND_PERI_BONDING_ENABLED,
					sizeof(uint8_t), &bonding);
	}

	// Initialize GATT attributes
	GGS_AddService(GATT_ALL_SERVICES); // GAP
	GATTServApp_AddService(GATT_ALL_SERVICES); // GATT attributes
	gatts_spp_init();

	// Set the GAP Characteristics
	GGS_SetParameter(GGS_DEVICE_NAME_ATT, sizeof(attDeviceName),
			 attDeviceName);

	// Setup a delayed profile startup
	tmos_set_event(bleperi_taskid, BLEPERI_EVT_START);

	LL_ConnectEventRegister(peripheralConnectEventCB);
}
