/* The WB5MMG's radio: its core runs ST's BLE_Zigbee_RFD in its dynamic concurrent mode, V1.25.0,
 * and the processor talks to it through IPCC with ST's transport layer, as ST's example
 * BLE_Zigbee_Dyn_SED does (STM32CubeWB v1.25.0), without ST's sequencer: the interrupts raise
 * flags, the main loop takes them in radio_poll(), and a command waits for its answer in place.
 * Bluetooth serves the phone's window (FRAMES.md); Zigbee is a sleepy end device with the clusters
 * of a thermostat (PRINCIPLE.md, The network). */

#include <string.h>

#include "app_common.h"
#include "stm32wbxx_ll_rcc.h"
#include "stm32wbxx_ll_system.h"
#include "ble_common.h"
#include "ble_core.h"
#include "hci_tl.h"
#include "otp.h"
#include "shci.h"
#include "shci_tl.h"
#include "tl.h"
#include "zigbee_interface.h"
#include "zcl/zcl.h"
#include "zcl/general/zcl.basic.h"
#include "zcl/general/zcl.identify.h"
#include "zcl/general/zcl.onoff.h"
#include "zcl/general/zcl.power.config.h"
#include "zcl/general/zcl.temp.meas.h"
#include "zcl/general/zcl.therm.h"
#include "zcl/general/zcl.therm.ui.h"
#include "zcl/general/zcl.time.h"
#include "zcl/general/zcl.wcm.h"

#include "../port.h"
#include "../../core/agni.h"
#include "../../core/crc32.h"
#include "../../core/frames.h"
#include "../../core/cells.h"
#include "../../core/net.h"
#include "../../core/settings.h"
#include "radio.h"

/* --- the mailboxes in SRAM2, as ST's example places them ------------------------------------ */

#define POOL_SIZE                    \
    (CFG_TLBLE_EVT_QUEUE_LENGTH * 4u \
     * DIVC(sizeof(TL_PacketHeader_t) + TL_BLE_EVENT_FRAME_SIZE, 4u))
#define SPARE (sizeof(TL_PacketHeader_t) + TL_EVT_HDR_SIZE + 255u)

PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static uint8_t evt_pool[POOL_SIZE];
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static TL_CmdPacket_t sys_cmd;
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static uint8_t sys_spare[SPARE];
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static uint8_t ble_spare[SPARE];
PLACE_IN_SECTION("MB_MEM1") ALIGN(4) static TL_CmdPacket_t ble_cmd;
PLACE_IN_SECTION("MB_MEM1") ALIGN(4) static TL_ZIGBEE_Config_t zb_config;
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static TL_CmdPacket_t zb_cmd;
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static uint8_t zb_notif_ack[SPARE];
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static uint8_t zb_request[SPARE];

/* --- what the interrupts raise and the main loop takes -------------------------------------- */

static volatile bool sys_evt, sys_rsp, ble_evt, ble_rsp, zb_ack, zb_notify, zb_req;
static TL_EvtPacket_t *volatile zb_notif_p, *volatile zb_req_p;
static bool ready;  /* the radio's core started and both stacks set up */
static uint32_t start_ms;
#define READY_MS 5000u

void IPCC_C1_RX_IRQHandler(void) { HW_IPCC_Rx_Handler(); }
void IPCC_C1_TX_IRQHandler(void) { HW_IPCC_Tx_Handler(); }

void shci_notify_asynch_evt(void *p) { (void)p; sys_evt = true; }
void shci_cmd_resp_release(uint32_t flag) { (void)flag; sys_rsp = true; }
void shci_cmd_resp_wait(uint32_t timeout)
{
    (void)timeout;
    while (!sys_rsp) {}
    sys_rsp = false;
}
void hci_notify_asynch_evt(void *p) { (void)p; ble_evt = true; }
void hci_cmd_resp_release(uint32_t flag) { (void)flag; ble_rsp = true; }
void hci_cmd_resp_wait(uint32_t timeout)
{
    (void)timeout;
    while (!ble_rsp) {}
    ble_rsp = false;
}

/* Zigbee's API runs in the radio's core: each call travels in zb_cmd and waits for its
 * acknowledgement, the core's own requests answered meanwhile, as ST's example does; its
 * notifications wait for the main loop. */
static bool in_notify;

static void zigbee_work(void)
{
    if (zb_req) {
        zb_req = false;
        Zigbee_M0RequestProcessing();
    }
    if (zb_notify && !in_notify) {
        zb_notify = false;
        in_notify = true;
        Zigbee_CallBackProcessing();
        in_notify = false;
    }
}

void ZIGBEE_CmdTransfer(void)
{
    const Zigbee_Cmd_Request_t *req = (const Zigbee_Cmd_Request_t *)zb_cmd.cmdserial.cmd.payload;
    zb_cmd.cmdserial.cmd.cmdcode = 0x280u;
    zb_cmd.cmdserial.cmd.plen = (uint8_t)(8u + req->Size * 4u);
    TL_ZIGBEE_SendM4RequestToM0();
    while (!zb_ack)
        if (zb_req) {
            zb_req = false;
            Zigbee_M0RequestProcessing();
        }
    zb_ack = false;
}
void ZIGBEE_CmdTransferWithNotif(void) { ZIGBEE_CmdTransfer(); }  /* Touchlink's, not used */
void Pre_ZigbeeCmdProcessing(void) { zigbee_work(); }
Zigbee_Cmd_Request_t *ZIGBEE_Get_OTCmdPayloadBuffer(void)
{
    return (Zigbee_Cmd_Request_t *)zb_cmd.cmdserial.cmd.payload;
}
Zigbee_Cmd_Request_t *ZIGBEE_Get_OTCmdRspPayloadBuffer(void)
{
    return (Zigbee_Cmd_Request_t *)((TL_EvtPacket_t *)&zb_cmd)->evtserial.evt.payload;
}
Zigbee_Cmd_Request_t *ZIGBEE_Get_NotificationPayloadBuffer(void)
{
    return (Zigbee_Cmd_Request_t *)zb_notif_p->evtserial.evt.payload;
}
Zigbee_Cmd_Request_t *ZIGBEE_Get_M0RequestPayloadBuffer(void)
{
    return (Zigbee_Cmd_Request_t *)zb_req_p->evtserial.evt.payload;
}
void TL_ZIGBEE_CmdEvtReceived(TL_EvtPacket_t *b) { (void)b; zb_ack = true; }
void TL_ZIGBEE_NotReceived(TL_EvtPacket_t *b)
{
    zb_notif_p = b;
    zb_notify = true;
}
void TL_ZIGBEE_M0RequestReceived(TL_EvtPacket_t *b)
{
    zb_req_p = b;
    zb_req = true;
}

/* --- Bluetooth: the phone's window (FRAMES.md) ---------------------------------------------- */

/* The unit's own service and its two characteristics, d6f3000x-7393-4a87-a84a-d79b32975f20:
 * 1 the service, 2 written to the unit, 3 notified from it; little-endian as the stack takes
 * them. */
#define AGNI_UUID(x) \
    {0x20, 0x5f, 0x97, 0x32, 0x9b, 0xd7, 0x4a, 0xa8, 0x87, 0x4a, 0x93, 0x73, x, 0x00, 0xf3, 0xd6}
#define FRAME_MAX 20u
#define NO_LINK 0xFFFFu
#define ADV_MIN 0x80u  /* 80 to 100 ms by 0.625 ms, ST's fast advertising; tried on the unit */
#define ADV_MAX 0xA0u

static const uint8_t name[] = {AD_TYPE_COMPLETE_LOCAL_NAME, 'A', 'g', 'n', 'i'};
static const uint8_t uuid_list[] = {AD_TYPE_128_BIT_SERV_UUID_CMPLT_LIST, 0x20, 0x5f, 0x97, 0x32,
                                    0x9b, 0xd7, 0x4a, 0xa8, 0x87, 0x4a, 0x93, 0x73, 0x01, 0x00,
                                    0xf3, 0xd6};
static uint16_t svc, to_unit, from_unit, link = NO_LINK;
static bool window, advertising, tx_full;

/* The public address as ST's example takes it: from the unique number where it is written,
 * otherwise from the OTP. */
static const uint8_t *address(void)
{
    static uint8_t a[6];
    const uint32_t udn = LL_FLASH_GetUDN();
    if (udn != 0xFFFFFFFFu) {
        const uint32_t company = LL_FLASH_GetSTCompanyID();
        a[0] = (uint8_t)udn;
        a[1] = (uint8_t)(udn >> 8);
        a[2] = (uint8_t)LL_FLASH_GetDeviceID();
        a[3] = (uint8_t)company;
        a[4] = (uint8_t)(company >> 8);
        a[5] = (uint8_t)(company >> 16);
        return a;
    }
    const uint8_t *otp = OTP_Read(0);
    return otp ? ((const OTP_ID0_t *)otp)->bd_address : a;
}

static void advertise(bool on)
{
    if (on && !advertising && link == NO_LINK)
        advertising = aci_gap_set_discoverable(ADV_IND, ADV_MIN, ADV_MAX, GAP_PUBLIC_ADDR,
                                               NO_WHITE_LIST_USE, sizeof name, name,
                                               sizeof uuid_list, uuid_list, 0, 0)
                      == BLE_STATUS_SUCCESS;
    else if (!on && advertising) {
        (void)aci_gap_set_non_discoverable();
        advertising = false;
    }
}

/* A Bluetooth listener's advertisement (net.c): not connectable, every 100 ms, stopped by the
 * main loop after 250 ms, which gives three: one at the start and one 100 to 110 ms after each
 * (the interval and the Core Specification's delay of up to 10 ms). The stack starts with its
 * own flags and transmit power as the data (ble_gap_aci.h, ACI_GAP_SET_DISCOVERABLE); the power
 * is taken out and the advertisement put in, its flags for the stack's. Whether the first of the
 * three already carries it is open. Left out while the window is open or its page is linked. */
#define LISTEN_ADV 0xA0u
#define LISTEN_MS 250u

static bool listening;
static uint32_t listen_until;

static void listen_stop(void)
{
    if (listening) {
        (void)aci_gap_set_non_discoverable();
        listening = false;
    }
}

void port_advertise(const uint8_t *ad, unsigned n)
{
    if (!ready || window || advertising || link != NO_LINK || n > 31u)
        return;
    listen_stop();
    if (aci_gap_set_discoverable(ADV_NONCONN_IND, LISTEN_ADV, LISTEN_ADV, GAP_PUBLIC_ADDR,
                                 NO_WHITE_LIST_USE, 0, NULL, 0, NULL, 0, 0)
        != BLE_STATUS_SUCCESS)
        return;
    listening = true;
    listen_until = port_ms() + LISTEN_MS;
    (void)aci_gap_delete_ad_type(AD_TYPE_TX_POWER_LEVEL);
    (void)aci_gap_update_adv_data((uint8_t)n, ad);
}

static void listen_due(void)
{
    if (listening && (int32_t)(port_ms() - listen_until) >= 0)
        listen_stop();
}

static uint32_t listen_left(uint32_t now)
{
    return !listening ? UINT32_MAX : (int32_t)(listen_until - now) > 0 ? listen_until - now : 0u;
}

static void ble_event(void *payload)
{
    tHCI_UserEvtRxParam *p = payload;
    const TL_Evt_t *e = &p->pckt->evtserial.evt;
    p->status = HCI_TL_UserEventFlow_Enable;
    if (e->evtcode == HCI_DISCONNECTION_COMPLETE_EVT_CODE) {
        link = NO_LINK;
        tx_full = false;
        frames_closed();
    } else if (e->evtcode == HCI_LE_META_EVT_CODE
               && (e->payload[0] == HCI_LE_CONNECTION_COMPLETE_SUBEVT_CODE
                   || e->payload[0] == HCI_LE_ENHANCED_CONNECTION_COMPLETE_SUBEVT_CODE)) {
        const hci_le_connection_complete_event_rp0 *c = (const void *)&e->payload[1];
        if (c->Status == BLE_STATUS_SUCCESS) {
            link = c->Connection_Handle;
            advertising = false;  /* the link ends the advertising */
        }
    } else if (e->evtcode == HCI_VENDOR_SPECIFIC_DEBUG_EVT_CODE) {
        const evt_blecore_aci *v = (const void *)e->payload;
        if (v->ecode == ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE) {
            const aci_gatt_attribute_modified_event_rp0 *m = (const void *)v->data;
            if (m->Attr_Handle == to_unit + 1u && m->Attr_Data_Length <= FRAME_MAX)
                frames_received(m->Attr_Data, m->Attr_Data_Length);
        } else if (v->ecode == ACI_GATT_TX_POOL_AVAILABLE_VSEVT_CODE && tx_full) {
            tx_full = false;
            frames_ready();
        }
    }
}

static void status_none(SHCI_TL_CmdStatus_t s) { (void)s; }
static void ble_status_none(HCI_TL_CmdStatus_t s) { (void)s; }

/* The values of ST's example (app_conf.h): one link is used, the rest are ST's sizes. */
static bool ble_start(void)
{
    HCI_TL_HciInitConf_t conf = {.p_cmdbuffer = (uint8_t *)&ble_cmd,
                                 .StatusNotCallBack = ble_status_none};
    hci_init(ble_event, &conf);
    SHCI_C2_Ble_Init_Cmd_Packet_t init;
    memset(&init, 0, sizeof init);  /* ST's buffer, hardware version and later fields unused */
    init.Param.NumAttrRecord = CFG_BLE_NUM_GATT_ATTRIBUTES;
    init.Param.NumAttrServ = CFG_BLE_NUM_GATT_SERVICES;
    init.Param.AttrValueArrSize = CFG_BLE_ATT_VALUE_ARRAY_SIZE;
    init.Param.NumOfLinks = CFG_BLE_NUM_LINK;
    init.Param.ExtendedPacketLengthEnable = CFG_BLE_DATA_LENGTH_EXTENSION;
    init.Param.PrWriteListSize = CFG_BLE_PREPARE_WRITE_LIST_SIZE;
    init.Param.MblockCount = CFG_BLE_MBLOCK_COUNT;
    init.Param.AttMtu = CFG_BLE_MAX_ATT_MTU;
    init.Param.PeripheralSca = CFG_BLE_PERIPHERAL_SCA;
    init.Param.CentralSca = CFG_BLE_CENTRAL_SCA;
    init.Param.LsSource = CFG_BLE_LS_SOURCE;
    init.Param.MaxConnEventLength = CFG_BLE_MAX_CONN_EVENT_LENGTH;
    init.Param.HsStartupTime = CFG_BLE_HSE_STARTUP_TIME;
    init.Param.ViterbiEnable = CFG_BLE_VITERBI_MODE;
    init.Param.Options = CFG_BLE_OPTIONS;
    init.Param.max_coc_initiator_nbr = CFG_BLE_MAX_COC_INITIATOR_NBR;
    init.Param.min_tx_power = CFG_BLE_MIN_TX_POWER;
    init.Param.max_tx_power = CFG_BLE_MAX_TX_POWER;
    if (SHCI_C2_BLE_Init(&init) != SHCI_Success)
        return false;
    uint16_t gap, name_char, look;
    const Service_UUID_t s = {.Service_UUID_128 = AGNI_UUID(0x01)};
    const Char_UUID_t to = {.Char_UUID_128 = AGNI_UUID(0x02)};
    const Char_UUID_t from = {.Char_UUID_128 = AGNI_UUID(0x03)};
    return hci_reset() == BLE_STATUS_SUCCESS
        && aci_hal_write_config_data(CONFIG_DATA_PUBADDR_OFFSET, CONFIG_DATA_PUBADDR_LEN, address())
               == BLE_STATUS_SUCCESS
        && aci_hal_set_tx_power_level(1, CFG_TX_POWER) == BLE_STATUS_SUCCESS
        && aci_gatt_init() == BLE_STATUS_SUCCESS
        && aci_gap_init(GAP_PERIPHERAL_ROLE, 0, sizeof name - 1u, &gap, &name_char, &look)
               == BLE_STATUS_SUCCESS
        && aci_gatt_update_char_value(gap, name_char, 0, sizeof name - 1u, &name[1])
               == BLE_STATUS_SUCCESS
        && aci_gap_set_io_capability(IO_CAP_NO_INPUT_NO_OUTPUT) == BLE_STATUS_SUCCESS
        && aci_gatt_add_service(UUID_TYPE_128, &s, PRIMARY_SERVICE, 6, &svc) == BLE_STATUS_SUCCESS
        && aci_gatt_add_char(svc, UUID_TYPE_128, &to, FRAME_MAX,
                             CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP, ATTR_PERMISSION_NONE,
                             GATT_NOTIFY_ATTRIBUTE_WRITE, 16, 1, &to_unit)
               == BLE_STATUS_SUCCESS
        && aci_gatt_add_char(svc, UUID_TYPE_128, &from, FRAME_MAX, CHAR_PROP_NOTIFY,
                             ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS, 16, 1, &from_unit)
               == BLE_STATUS_SUCCESS;
}

void port_window(bool open)
{
    window = open;
    if (!ready)
        return;
    listen_stop();
    advertise(open);
    if (!open && link != NO_LINK)
        (void)hci_disconnect(link, HCI_REMOTE_USER_TERMINATED_CONNECTION_ERR_CODE);
}

bool port_frame(const uint8_t *frame, unsigned n)
{
    if (!ready || link == NO_LINK || n > FRAME_MAX)
        return true;  /* no page to take it: the window ends by frames_closed() */
    if (aci_gatt_update_char_value(svc, from_unit, 0, (uint8_t)n, frame)
        == BLE_STATUS_INSUFFICIENT_RESOURCES) {
        tx_full = true;
        return false;
    }
    return true;
}

/* --- Zigbee: a sleepy end device with a thermostat's clusters (PRINCIPLE.md, The network) ----- */

#define ENDPOINT 1u
#define POLL_MS 7500u      /* the unit asks its parent every 7.5 s */
#define ED_TIMEOUT 8u      /* the parent keeps the unit 60 x 2^8 s, through a change of cells */
#define SYS_MODE_OFF 0x00  /* SystemMode as the ESP Zigbee SDK's ZCL Thermostat lists it */
#define SYS_MODE_COOL 0x03
#define SYS_MODE_HEAT 0x04
#define RUNNING_HEAT 0x0001u
#define RUNNING_COOL 0x0002u
#define INT16_NONE (-0x8000)  /* the ZCL's invalid int16 */
#define UINT16_NONE 0xFFFF

static struct ZigBeeT *zb;
static struct ZbZclClusterT *therm, *therm_ui, *temp, *rh, *timec, *onoff, *power;
static bool joined, joining, dirty;
static bool stopped;    /* the unit left the network: a joining that ends after it is undone */
static bool forget_due; /* the kept copies to erase and the leaving to tell, from the main loop */
static bool left_told;  /* the network told the unit to leave: the core told from the main loop */
static uint32_t poll_at;
static int32_t held[NET_ITEMS];  /* the core's last report of each item */
static bool held_any[NET_ITEMS];

static enum ZclStatusCodeT written(struct ZbZclClusterT *c, struct ZbZclAttrCbInfoT *i);

#define WRITABLE (ZCL_ATTR_FLAG_WRITABLE | ZCL_ATTR_FLAG_REPORTABLE | ZCL_ATTR_FLAG_CB_WRITE)
#define WRITTEN (ZCL_ATTR_FLAG_WRITABLE | ZCL_ATTR_FLAG_CB_WRITE)  /* written, not reported */
static const struct ZbZclAttrT therm_attrs[] = {
    {ZCL_THERM_SVR_ATTR_OCCUP_COOL_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_OCCUP_HEAT_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_MIN_HEAT_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_MAX_HEAT_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_SYSTEM_MODE, ZCL_DATATYPE_ENUMERATION_8BIT, WRITABLE, 0, written, {0, 0},
     {0, 0}},
    {ZCL_THERM_SVR_ATTR_NUM_WEEKLY_TRANSITIONS, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_NONE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_NUM_DAILY_TRANSITIONS, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_NONE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_PROG_OPER_MODE, ZCL_DATATYPE_BITMAP_8BIT, WRITABLE, 0, written, {0, 0},
     {0, 0}},
    /* the raise and the gateway's hold: whether one runs, and its time in minutes */
    {ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD, ZCL_DATATYPE_ENUMERATION_8BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD_DUR, ZCL_DATATYPE_UNSIGNED_16BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_RUNNING_STATE, ZCL_DATATYPE_BITMAP_16BIT, ZCL_ATTR_FLAG_REPORTABLE, 0, NULL,
     {0, 0}, {0, 0}},
    /* the snowflake: its temperature the unoccupied heating setpoint, its mode not occupied */
    {ZCL_THERM_SVR_ATTR_OCCUPANCY, ZCL_DATATYPE_BITMAP_8BIT, ZCL_ATTR_FLAG_NONE, 0, NULL, {0, 0},
     {0, 0}},
    {ZCL_THERM_SVR_ATTR_UNOCCUP_HEAT_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITTEN, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_MIN_COOL_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITTEN, 0, written, {0, 0},
     {0, 0}},
    {ZCL_THERM_SVR_ATTR_MAX_COOL_SETPOINT, ZCL_DATATYPE_SIGNED_16BIT, WRITTEN, 0, written, {0, 0},
     {0, 0}},
    {ZCL_THERM_SVR_ATTR_CONTROL_SEQ_OPER, ZCL_DATATYPE_ENUMERATION_8BIT, ZCL_ATTR_FLAG_NONE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_THERM_SVR_ATTR_START_OF_WEEK, ZCL_DATATYPE_ENUMERATION_8BIT, ZCL_ATTR_FLAG_NONE, 0, NULL,
     {0, 0}, {0, 0}},
};
/* The cells (ZCL revision 6, 3.3.2.2.3 and 3.3.2.2.4): the voltage at rest by 100 mV, the per
 * cent by halves, AA, two of them, and the alarm's state. */
static const struct ZbZclAttrT power_attrs[] = {
    {ZCL_POWER_CONFIG_ATTR_BATTERY_VOLTAGE, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_NONE, 0, NULL,
     {0, 0}, {0, 0}},
    {ZCL_POWER_CONFIG_ATTR_BATTERY_PCT, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_REPORTABLE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_POWER_CONFIG_ATTR_BATTERY_SIZE, ZCL_DATATYPE_ENUMERATION_8BIT, ZCL_ATTR_FLAG_NONE, 0, NULL,
     {0, 0}, {0, 0}},
    {ZCL_POWER_CONFIG_ATTR_BATTERY_QUANTITY, ZCL_DATATYPE_UNSIGNED_8BIT, ZCL_ATTR_FLAG_NONE, 0,
     NULL, {0, 0}, {0, 0}},
    {ZCL_POWER_CONFIG_ATTR_BATTERY_ALARM_STATE, ZCL_DATATYPE_BITMAP_32BIT,
     ZCL_ATTR_FLAG_REPORTABLE, 0, NULL, {0, 0}, {0, 0}},
};
static const struct ZbZclAttrT ui_attrs[] = {
    {ZCL_THERM_UI_SVR_ATTR_DISPLAY_MODE, ZCL_DATATYPE_ENUMERATION_8BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
    {ZCL_THERM_UI_SVR_ATTR_KEYPAD_LOCKOUT, ZCL_DATATYPE_ENUMERATION_8BIT, WRITABLE, 0, written,
     {0, 0}, {0, 0}},
};
static const struct ZbZclAttrT time_attrs[] = {
    {ZCL_TIME_ATTR_TIME_ZONE, ZCL_DATATYPE_SIGNED_32BIT, WRITABLE, 0, written, {0, 0}, {0, 0}},
};

static void attr(struct ZbZclClusterT *c, uint16_t id, long long v)
{
    if (c)
        (void)ZbZclAttrIntegerWrite(c, id, v);
}

static void on_off(bool on)
{
    if (joined && onoff)
        (void)(on ? ZbZclOnOffClientOnReq(onoff, ZbApsAddrBinding, NULL, NULL)
                  : ZbZclOnOffClientOffReq(onoff, ZbApsAddrBinding, NULL, NULL));
}

/* The core's report into the clusters (PRINCIPLE.md, The network). */
static void apply(net_item_t item, int32_t v)
{
    const bool cooling = held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING;
    switch (item) {
    case NET_ROOM:
        attr(therm, ZCL_THERM_SVR_ATTR_LOCAL_TEMP, v == NET_NONE ? INT16_NONE : v);
        attr(temp, ZCL_TEMP_MEAS_ATTR_MEAS_VAL, v == NET_NONE ? INT16_NONE : v);
        break;
    case NET_HUMIDITY: attr(rh, ZCL_WC_MEAS_ATTR_MEAS_VAL, v == NET_NONE ? UINT16_NONE : v); break;
    case NET_HEATING:
        attr(therm, ZCL_THERM_SVR_ATTR_RUNNING_STATE,
             v ? (cooling ? RUNNING_COOL : RUNNING_HEAT) : 0);
        break;
    case NET_SET:
        attr(therm, cooling ? ZCL_THERM_SVR_ATTR_OCCUP_COOL_SETPOINT
                            : ZCL_THERM_SVR_ATTR_OCCUP_HEAT_SETPOINT, v);
        break;
    case NET_SCHEDULE: attr(therm, ZCL_THERM_SVR_ATTR_PROG_OPER_MODE, v & 1); break;
    case NET_HOLD: attr(therm, ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD, v & 1); break;
    case NET_HOLD_MIN: attr(therm, ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD_DUR, v); break;
    case NET_LOWEST:  /* one pair of limits, the heating's and the cooling's alike */
        attr(therm, ZCL_THERM_SVR_ATTR_MIN_HEAT_SETPOINT, v);
        attr(therm, ZCL_THERM_SVR_ATTR_MIN_COOL_SETPOINT, v);
        break;
    case NET_HIGHEST:
        attr(therm, ZCL_THERM_SVR_ATTR_MAX_HEAT_SETPOINT, v);
        attr(therm, ZCL_THERM_SVR_ATTR_MAX_COOL_SETPOINT, v);
        break;
    case NET_SNOWFLAKE: attr(therm, ZCL_THERM_SVR_ATTR_UNOCCUP_HEAT_SETPOINT, v); break;
    case NET_OCCUPIED: attr(therm, ZCL_THERM_SVR_ATTR_OCCUPANCY, v & 1); break;
    case NET_CELLS:  /* the alarm's state: bit 1 from weak down, bit 0 too when empty or bad */
        attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_ALARM_STATE,
             v >= (int32_t)CELLS_EMPTY ? 3 : v == (int32_t)CELLS_WEAK ? 2 : 0);
        break;
    case NET_CELLS_MV: attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_VOLTAGE, (v + 50) / 100); break;
    case NET_CELLS_PCT: attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_PCT, v * 2); break;
    case NET_RIGHTS: attr(therm_ui, ZCL_THERM_UI_SVR_ATTR_KEYPAD_LOCKOUT, v); break;
    case NET_UNITS: attr(therm_ui, ZCL_THERM_UI_SVR_ATTR_DISPLAY_MODE, v); break;
    case NET_ZONE: attr(timec, ZCL_TIME_ATTR_TIME_ZONE, (long long)v * 3600); break;
    case NET_OUTPUT:  /* the thermometer reads Off: its output never switches */
        attr(therm, ZCL_THERM_SVR_ATTR_SYSTEM_MODE,
             v == OUTPUT_HEATING   ? SYS_MODE_HEAT
             : v == OUTPUT_COOLING ? SYS_MODE_COOL
                                   : SYS_MODE_OFF);
        break;
    default: break;
    }
}

void port_report(net_item_t item, int32_t value)
{
    if ((unsigned)item >= NET_ITEMS)
        return;
    const bool was = held_any[item] ? held[item] != 0 : false;
    held[item] = value;
    held_any[item] = true;
    apply(item, value);
    if (item == NET_HEATING && (value != 0) != was)
        on_off(value != 0);  /* to a bound switch, for direct binding */
}

/* A gateway's write: true where the core takes it, so that the stack answers success. */
static bool from_gateway(uint16_t cluster, uint16_t id, int32_t v, int32_t *stored)
{
    const bool cooling = held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING;
    *stored = v;
    if (cluster == ZCL_CLUSTER_HVAC_THERMOSTAT) {
        switch (id) {
        case ZCL_THERM_SVR_ATTR_OCCUP_HEAT_SETPOINT: return !cooling && net_write(NET_SET, v);
        case ZCL_THERM_SVR_ATTR_OCCUP_COOL_SETPOINT: return cooling && net_write(NET_SET, v);
        case ZCL_THERM_SVR_ATTR_MIN_HEAT_SETPOINT:
        case ZCL_THERM_SVR_ATTR_MIN_COOL_SETPOINT: return net_write(NET_LOWEST, v);
        case ZCL_THERM_SVR_ATTR_MAX_HEAT_SETPOINT:
        case ZCL_THERM_SVR_ATTR_MAX_COOL_SETPOINT: return net_write(NET_HIGHEST, v);
        case ZCL_THERM_SVR_ATTR_UNOCCUP_HEAT_SETPOINT: return net_write(NET_SNOWFLAKE, v);
        case ZCL_THERM_SVR_ATTR_SYSTEM_MODE:
            return (v == SYS_MODE_HEAT && net_write(NET_OUTPUT, OUTPUT_HEATING))
                || (v == SYS_MODE_COOL && net_write(NET_OUTPUT, OUTPUT_COOLING));
        case ZCL_THERM_SVR_ATTR_PROG_OPER_MODE:
            *stored = v & 1;  /* bits 1 and 2 not used, read 0 */
            return net_write(NET_SCHEDULE, v & 1);
        case ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD: return net_write(NET_HOLD, v);
        case ZCL_THERM_SVR_ATTR_TEMP_SETPOINT_HOLD_DUR: return net_write(NET_HOLD_MIN, v);
        default: return false;
        }
    }
    if (cluster == ZCL_CLUSTER_HVAC_THERMOSTAT_UI)
        return net_write(id == ZCL_THERM_UI_SVR_ATTR_DISPLAY_MODE ? NET_UNITS : NET_RIGHTS, v);
    if (cluster == ZCL_CLUSTER_TIME)
        return v % 3600 == 0 && net_write(NET_ZONE, v / 3600);
    return false;
}

static enum ZclStatusCodeT written(struct ZbZclClusterT *c, struct ZbZclAttrCbInfoT *i)
{
    if (i->type != ZCL_ATTR_CB_TYPE_WRITE)
        return ZCL_STATUS_SUCCESS;
    const enum ZclDataTypeT t = i->info->dataType;
    const unsigned n = t == ZCL_DATATYPE_SIGNED_32BIT ? 4u
                     : t == ZCL_DATATYPE_SIGNED_16BIT || t == ZCL_DATATYPE_BITMAP_16BIT
                       || t == ZCL_DATATYPE_UNSIGNED_16BIT ? 2u : 1u;
    if (i->zcl_len < n)
        return ZCL_STATUS_INVALID_VALUE;
    const uint8_t *d = i->zcl_data;
    int32_t v = n == 4u ? (int32_t)((uint32_t)d[0] | (uint32_t)d[1] << 8 | (uint32_t)d[2] << 16
                                    | (uint32_t)d[3] << 24)
              : n == 2u ? (t == ZCL_DATATYPE_SIGNED_16BIT ? (int16_t)(d[0] | d[1] << 8)
                                                          : (int32_t)(d[0] | d[1] << 8))
                        : d[0];
    if (i->src && !(i->write_mode & ZCL_ATTR_WRITE_FLAG_FORCE)) {
        if (i->write_mode & ZCL_ATTR_WRITE_FLAG_TEST)
            return ZCL_STATUS_SUCCESS;
        if (!from_gateway(ZbZclClusterGetClusterId(c), i->info->attributeId, v, &v))
            return ZCL_STATUS_INVALID_VALUE;
    }
    if (i->attr_data) {
        uint8_t *a = i->attr_data;
        for (unsigned k = 0; k < n; k++)
            a[k] = (uint8_t)((uint32_t)v >> (8u * k));
    }
    return ZCL_STATUS_SUCCESS;
}

/* The weekly schedule as Z: a day's transitions, the heating or the cooling setpoint by the
 * output; the ZCL's days from Sunday, the core's from Monday. */
static uint8_t to_core(uint8_t zcl) { return (uint8_t)((zcl >> 1 & 0x3Fu) | (zcl & 1u) << 6); }

static enum ZclStatusCodeT set_weekly(struct ZbZclClusterT *c, void *arg,
                                      struct ZbZclThermWeeklySchedT *req,
                                      struct ZbZclAddrInfoT *src)
{
    (void)c; (void)arg; (void)src;
    const bool heat = req->mode_for_seq & ZCL_THERM_MODE_HEAT_SETPOINT_PRESENT;
    if (req->num_transitions > ZCL_THERM_NUM_TRANSITIONS_MAX
        || !(req->mode_for_seq & (ZCL_THERM_MODE_HEAT_SETPOINT_PRESENT
                                  | ZCL_THERM_MODE_COOL_SETPOINT_PRESENT)))
        return ZCL_STATUS_INVALID_VALUE;
    change_t ch[ZCL_THERM_NUM_TRANSITIONS_MAX];
    for (unsigned k = 0; k < req->num_transitions; k++) {
        ch[k].minute = req->transitions[k].transition_time;
        const struct ZbZclThermTransitionsT *t = &req->transitions[k];
        ch[k].value = heat ? t->heat_set_point : t->cool_set_point;
    }
    return net_schedule(to_core(req->day_of_week_seq), req->num_transitions, ch)
               ? ZCL_STATUS_SUCCESS : ZCL_STATUS_INVALID_VALUE;
}

/* Each day asked answered by itself, its changes ten to a response. */
static enum ZclStatusCodeT get_weekly(struct ZbZclClusterT *c, void *arg,
                                      struct ZbZclThermCliGetWeeklyT *req,
                                      struct ZbZclAddrInfoT *src)
{
    (void)arg;
    const program_t *z = net_z();
    const bool cooling = held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING;
    for (unsigned zd = 0; zd < 7; zd++) {
        if (!(req->days_to_return >> zd & 1u))
            continue;
        const unsigned d = (zd + 6u) % 7u;  /* Sunday is the core's day 6 */
        unsigned k = 0;
        do {
            struct ZbZclThermWeeklySchedT r;
            memset(&r, 0, sizeof r);
            r.day_of_week_seq = (uint8_t)(1u << zd);
            r.mode_for_seq = cooling ? ZCL_THERM_MODE_COOL_SETPOINT_PRESENT
                                     : ZCL_THERM_MODE_HEAT_SETPOINT_PRESENT;
            while (k < PER_DAY && z->day[d][k].minute != CHANGE_NONE
                   && r.num_transitions < ZCL_THERM_NUM_TRANSITIONS_MAX) {
                struct ZbZclThermTransitionsT *t = &r.transitions[r.num_transitions++];
                t->transition_time = z->day[d][k].minute;
                t->heat_set_point = cooling ? 0 : z->day[d][k].value;
                t->cool_set_point = cooling ? z->day[d][k].value : 0;
                k++;
            }
            (void)ZbZclThermServerGetWeeklySchedRsp(c, src, &r);
        } while (k < PER_DAY && z->day[d][k].minute != CHANGE_NONE);
    }
    return ZCL_STATUS_SUCCESS_NO_DEFAULT_RESPONSE;
}

static enum ZclStatusCodeT clear_weekly(struct ZbZclClusterT *c, void *arg,
                                        struct ZbZclAddrInfoT *src)
{
    (void)c; (void)arg; (void)src;
    net_schedule_clear();
    return ZCL_STATUS_SUCCESS;
}

/* Setpoint Raise/Lower (ZCL revision 6, 6.3.2.3.1): the set temperature moved by the amount, in
 * 0.1 C, where the mode names the setpoint in use, 0 heating or 1 cooling, or both, 2; taken as
 * a write of it is, while the gateway's program runs. */
static enum ZclStatusCodeT raise_lower(struct ZbZclClusterT *c, void *arg,
                                       struct ZbZclThermCliSetpointT *req,
                                       struct ZbZclAddrInfoT *src)
{
    (void)c; (void)arg; (void)src;
    const bool cooling = held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING;
    if (!held_any[NET_SET] || req->mode > 2u || (req->mode != 2u && (req->mode == 1u) != cooling))
        return ZCL_STATUS_INVALID_VALUE;
    return net_write(NET_SET, held[NET_SET] + req->amount * 10) ? ZCL_STATUS_SUCCESS
                                                                 : ZCL_STATUS_INVALID_VALUE;
}

static enum ZclStatusCodeT relay_log(struct ZbZclClusterT *c, void *arg, struct ZbZclAddrInfoT *src)
{
    (void)c; (void)arg; (void)src;
    return ZCL_STATUS_UNSUPP_COMMAND;
}

static uint32_t get_time(struct ZbZclClusterT *c, void *arg)
{
    (void)c; (void)arg;
    return port_clock();
}

static void set_time(struct ZbZclClusterT *c, uint32_t t, void *arg)
{
    (void)c; (void)arg;
    (void)net_write(NET_TIME, (int32_t)t);
}

/* The stack's data in the flash, two pages in turn, the newer whole copy counting: a header of
 * its number, length and check, written after the data. ST's example keeps 4 kB at most. */
#define KEEP_MAX (4096u - 16u)
static uint8_t keep_buf[KEEP_MAX];

struct keep_head {
    uint32_t number, len, crc, spare;
};

static bool kept(unsigned page, struct keep_head *h)
{
    return port_flash_read(REGION_NETWORK, page * 4096u, h, sizeof *h) && h->number != 0xFFFFFFFFu
        && h->len && h->len <= KEEP_MAX
        && port_flash_read(REGION_NETWORK, page * 4096u + 16u, keep_buf, h->len)
        && crc32(0, keep_buf, h->len) == h->crc;
}

static int newest(struct keep_head *h)  /* the page of the newest copy, its data in keep_buf */
{
    struct keep_head a, b;
    const bool ka = kept(0, &a), kb = kept(1, &b) && (!ka || b.number > a.number);
    if (kb) {
        *h = b;
        return 1;
    }
    if (ka && kept(0, &a)) {
        *h = a;
        return 0;
    }
    return -1;
}

static void keep(void)
{
    struct keep_head h;
    const int page = newest(&h);
    const uint32_t number = page < 0 ? 0u : h.number + 1u;
    const unsigned len = ZbPersistGet(zb, keep_buf, KEEP_MAX);
    if (!len || len > KEEP_MAX)
        return;
    const unsigned to = page == 0 ? 1u : 0u, padded = (len + 7u) & ~7u;
    memset(keep_buf + len, 0xFF, padded - len);
    h = (struct keep_head){number, len, crc32(0, keep_buf, len), 0xFFFFFFFFu};
    if (port_flash_erase(REGION_NETWORK, to)
        && port_flash_write(REGION_NETWORK, to * 4096u + 16u, keep_buf, padded)
        && port_flash_write(REGION_NETWORK, to * 4096u, &h, sizeof h))
        dirty = false;
}

void port_network_keep(void)
{
    if (joined && dirty)
        keep();
}

static void persist_changed(struct ZigBeeT *z, void *arg)
{
    (void)z; (void)arg;
    dirty = true;
}

/* Off the network: the kept copies erased, so that no start finds it again. */
static void forget(void)
{
    joined = joining = dirty = false;
    struct keep_head h;
    for (unsigned page = 0; page < 2u; page++)
        if (port_flash_read(REGION_NETWORK, page * 4096u, &h, sizeof h) && h.number != 0xFFFFFFFFu)
            (void)port_flash_erase(REGION_NETWORK, page);
}

static void leave_done(struct ZbNlmeLeaveConfT *conf, void *arg) { (void)conf; (void)arg; }

/* The network's leave, as the gateway sends it when the unit is removed there: Zigbee's
 * NLME-LEAVE.indication names no address where the device itself is the one removed; the unit's
 * own address is taken the same, which of the two ST's stack gives **not read**. A leave that
 * asks for a rejoin keeps the network. Only noted here, inside the stack's call. */
static enum zb_msg_filter_rc leave_seen(struct ZigBeeT *z, uint32_t id, void *msg, void *arg)
{
    const struct ZbNlmeLeaveIndT *i = msg;
    (void)arg;
    if (id == ZB_MSG_FILTER_LEAVE_IND && !i->rejoin
        && (i->deviceAddr == 0u || i->deviceAddr == ZbExtendedAddress(z)))
        left_told = true;
    return ZB_MSG_CONTINUE;
}

static void started(enum ZbStatusCodeT status, void *arg)
{
    (void)arg;
    joining = false;
    joined = status == ZB_STATUS_SUCCESS;
    if (joined && stopped) {  /* left meanwhile: off it again */
        const enum ZbStatusCodeT asked = ZbLeaveReq(zb, leave_done, NULL);
        (void)asked;
        joined = false;
        return;
    }
    if (joined) {
        poll_at = port_ms() + POLL_MS;
        dirty = true;
        keep();  /* at once: the unit rejoins after a change of cells without pairing */
        for (unsigned k = 0; k < NET_ITEMS; k++)
            if (held_any[k])
                apply((net_item_t)k, held[k]);
    }
}

/* The gateway's Identify: the display blinks for IdentifyTime, and stops where the stack stops it
 * (ui_identify). */
static void identify(struct ZbZclClusterT *cluster, enum ZbZclIdentifyServerStateT state, void *arg)
{
    enum ZclDataTypeT type;
    enum ZclStatusCodeT status;
    (void)arg;
    const long long t = state == ZCL_IDENTIFY_START
                      ? ZbZclAttrIntegerRead(cluster, ZCL_IDENTIFY_ATTR_TIME, &type, &status) : 0;
    (void)net_write(NET_IDENTIFY, t > 0 && t <= UINT16_MAX ? (int32_t)t : 0);
}

static struct ZbZclClusterT *with(struct ZbZclClusterT *c)
{
    if (c)
        (void)ZbZclClusterEndpointRegister(c);
    return c;
}

static void text(uint16_t id, const char *s)  /* a ZCL character string: its length first */
{
    uint8_t b[16];
    const unsigned n = (unsigned)strlen(s);
    b[0] = (uint8_t)n;
    memcpy(&b[1], s, n);
    (void)ZbZclBasicWriteDirect(zb, ENDPOINT, id, b, n + 1u);
}

static bool zigbee_start(void)
{
    zb_config.p_ZigbeeOtCmdRspBuffer = (uint8_t *)&zb_cmd;
    zb_config.p_ZigbeeNotAckBuffer = zb_notif_ack;
    zb_config.p_ZigbeeNotifRequestBuffer = zb_request;
    TL_ZIGBEE_Init(&zb_config);
    if (SHCI_C2_ZIGBEE_Init() != SHCI_Success || !(zb = ZbInit(0, NULL, NULL)))
        return false;
    struct ZbApsmeAddEndpointReqT req;
    struct ZbApsmeAddEndpointConfT conf;
    memset(&req, 0, sizeof req);
    req.profileId = ZCL_PROFILE_HOME_AUTOMATION;
    req.deviceId = ZCL_DEVICE_THERMOSTAT;
    req.endpoint = ENDPOINT;
    ZbZclAddEndpoint(zb, &req, &conf);
    if (conf.status != ZB_STATUS_SUCCESS)
        return false;
    text(ZCL_BASIC_ATTR_MFR_NAME, "Project-NIC");
    text(ZCL_BASIC_ATTR_MODEL_NAME, "NIC-Agni");
    static const uint8_t battery = ZCL_BASIC_POWER_BATTERY;
    (void)ZbZclBasicWriteDirect(zb, ENDPOINT, ZCL_BASIC_ATTR_POWER_SOURCE, &battery, 1u);

    static struct ZbZclThermServerCallbacksT therm_cb = {raise_lower, set_weekly, get_weekly,
                                                        clear_weekly, relay_log};
    static struct ZbZclTimeServerCallbacks time_cb = {get_time, set_time};
    therm = with(ZbZclThermServerAlloc(zb, ENDPOINT, &therm_cb, NULL));
    therm_ui = with(ZbZclThermUiServerAlloc(zb, ENDPOINT));
    timec = with(ZbZclTimeServerAlloc(zb, ENDPOINT, &time_cb, NULL));
    /* the sensor's range, −40 to 125 °C and 0 to 100 % (Sensirion SHT4x V7.3) */
    temp = with(ZbZclTempMeasServerAlloc(zb, ENDPOINT, -4000, 12500, 0));
    rh = with(ZbZclWaterContentMeasServerAlloc(zb, ENDPOINT, ZCL_CLUSTER_MEAS_HUMIDITY, 0, 10000));
    power = with(ZbZclPowerConfigServerAlloc(zb, ENDPOINT));
    struct ZbZclClusterT *const id = with(ZbZclIdentifyServerAlloc(zb, ENDPOINT, NULL));
    if (id)
        ZbZclIdentifyServerSetCallback(id, identify);
    onoff = with(ZbZclOnOffClientAlloc(zb, ENDPOINT));
    if (!therm || !therm_ui || !timec)
        return false;
    (void)ZbZclAttrAppendList(therm, therm_attrs, ZCL_ATTR_LIST_LEN(therm_attrs));
    (void)ZbZclAttrAppendList(therm_ui, ui_attrs, ZCL_ATTR_LIST_LEN(ui_attrs));
    (void)ZbZclAttrAppendList(timec, time_attrs, ZCL_ATTR_LIST_LEN(time_attrs));
    if (power)
        (void)ZbZclAttrAppendList(power, power_attrs, ZCL_ATTR_LIST_LEN(power_attrs));
    attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_SIZE, ZCL_POWER_CONFIG_BATTERY_SIZE_AA);
    attr(power, ZCL_POWER_CONFIG_ATTR_BATTERY_QUANTITY, 2);
    /* heating and cooling both, the output choosing; the week from Monday */
    attr(therm, ZCL_THERM_SVR_ATTR_CONTROL_SEQ_OPER, ZCL_THERM_CONTROL_OPERCOOL_HEAT);
    attr(therm, ZCL_THERM_SVR_ATTR_START_OF_WEEK, 1);
    attr(therm, ZCL_THERM_SVR_ATTR_NUM_DAILY_TRANSITIONS, PER_DAY);
    attr(therm, ZCL_THERM_SVR_ATTR_NUM_WEEKLY_TRANSITIONS, 254);  /* PRINCIPLE.md, The counts */
    for (unsigned k = 0; k < NET_ITEMS; k++)
        if (held_any[k])
            apply((net_item_t)k, held[k]);

    (void)ZbPersistNotifyRegister(zb, persist_changed, NULL);
    (void)ZbMsgFilterRegister(zb, ZB_MSG_FILTER_LEAVE_IND, ZB_MSG_DEFAULT_PRIO, leave_seen, NULL);
    struct keep_head h;
    if (newest(&h) < 0)
        return true;
    if (agni_settings()[S_NETWORK] != NETWORK_ZIGBEE || stopped) {
        forget_due = true;  /* a network kept that the settings no longer name */
        return true;
    }
    joining = true;
    if (ZbStartupPersist(zb, keep_buf, h.len, NULL, started, NULL) != ZB_STATUS_SUCCESS)
        joining = false;
    return true;
}

bool port_network_joined(void) { return joined; }

/* Zigbee joins with its default link key (PRINCIPLE.md): no setup code. */
bool port_network_code(const char **qr, const char **manual)
{
    (void)qr;
    (void)manual;
    return false;
}

/* The menu's joining: any channel, the Home Automation link key, an end device asleep between its
 * polls, on cells (the capability's bits, ST's zigbee.h). */
void port_network_join(void)
{
    if (!ready || !zb || joining)
        return;
    struct ZbStartupT cfg;
    ZbStartupConfigGetProDefaults(&cfg);
    cfg.startupControl = ZbStartTypeJoin;
    memcpy(cfg.security.preconfiguredLinkKey, sec_key_ha, ZB_SEC_KEYSIZE);
    cfg.channelList.count = 1;
    cfg.channelList.list[0].page = 0;
    cfg.channelList.list[0].channelMask = WPAN_CHANNELMASK_2400MHZ;
    cfg.capability &= (uint8_t)~(MCP_ASSOC_CAP_RXONIDLE | MCP_ASSOC_CAP_DEV_TYPE
                                 | MCP_ASSOC_CAP_ALT_COORD | MCP_ASSOC_CAP_PWR_SRC);
    cfg.endDeviceTimeout = ED_TIMEOUT;
    joined = false;
    stopped = false;
    joining = ZbStartup(zb, &cfg, started, NULL) == ZB_STATUS_SUCCESS;
}

/* The unit leaves: the network told where the unit is on it, the leave's answer not waited for,
 * and the kept copies erased. Before the radio's core is ready the erase alone, at its start. */
void port_network_leave(void)
{
    stopped = true;
    if (ready && zb && joined) {
        const enum ZbStatusCodeT asked = ZbLeaveReq(zb, leave_done, NULL);
        (void)asked;
    }
    forget();
}

static void polled(struct ZbNlmeSyncConfT *conf, void *arg) { (void)conf; (void)arg; }

/* --- the port's calls ---------------------------------------------------------------------- */

static void sys_event(void *payload)
{
    const TL_AsynchEvt_t *e =
        (const TL_AsynchEvt_t *)((tSHCI_UserEvtRxParam *)payload)->pckt->evtserial.evt.payload;
    if (e->subevtcode == SHCI_SUB_EVT_CODE_READY && !ready) {
        const bool ble = ble_start();
        ready = zigbee_start() || ble;
        if (ready && window)
            advertise(true);
    }
}

/* As ST's example: HSI after Stop for the radio's clocks, the RF wake-up by the LSE, CPU2 let into
 * its deepest mode, then the mailboxes and CPU2 started. */
void radio_start(void)
{
    start_ms = port_ms();
    for (unsigned k = 0; k < NET_ITEMS; k++)
        held[k] = NET_NONE;
    LL_RCC_HSI_EnableAutoFromStop();
    LL_RCC_SetRFWKPClockSource(LL_RCC_RFWKP_CLKSOURCE_LSE);
    LL_C2_PWR_SetPowerMode(LL_PWR_MODE_SHUTDOWN);
    TL_Init();
    SHCI_TL_HciInitConf_t sc = {.p_cmdbuffer = (uint8_t *)&sys_cmd,
                                .StatusNotCallBack = status_none};
    shci_init(sys_event, &sc);
    TL_MM_Config_t mm = {.p_BleSpareEvtBuffer = ble_spare,
                         .p_SystemSpareEvtBuffer = sys_spare,
                         .p_AsynchEvtPool = evt_pool,
                         .AsynchEvtPoolSize = POOL_SIZE};
    TL_MM_Init(&mm);
    TL_Enable();
}

void radio_events(void)
{
    if (sys_evt) {
        sys_evt = false;
        shci_user_evt_proc();
    }
    if (ble_evt) {
        ble_evt = false;
        hci_user_evt_proc();
    }
    zigbee_work();
    listen_due();
    if (forget_due) {
        forget_due = false;
        forget();
    }
    if (left_told) {
        left_told = false;
        forget();
        net_left();
    }
}

void radio_poll(void)
{
    radio_events();
    if (joined && (int32_t)(port_ms() - poll_at) >= 0) {
        poll_at += POLL_MS;
        if ((int32_t)(port_ms() - poll_at) >= 0)
            poll_at = port_ms() + POLL_MS;  /* a long stop */
        struct ZbNlmeSyncReqT r = {.track = false};
        const enum ZbStatusCodeT asked = ZbNlmeSyncReq(zb, &r, polled, NULL);
        (void)asked;
    }
}

uint32_t radio_due(uint32_t now)
{
    const uint32_t poll = joined ? ((int32_t)(poll_at - now) > 0 ? poll_at - now : 0u)
                                 : UINT32_MAX;
    const uint32_t listen = listen_left(now);
    return listen < poll ? listen : poll;
}

/* Before the sleep that the lid alone ends, where the main loop would not stop it: a listener's
 * advertisement still going is waited out, the radio's core sending it by itself, and stopped. */
void radio_listen_end(void)
{
    while (listening && listen_left(port_ms()))
        ;
    listen_stop();
}

/* Until both stacks are set up, and while an event waits, the processor stays awake, as ST's
 * example keeps it out of Stop until its start is done; a radio that does not start within 5 s, a
 * bound of the port's own, lets it sleep. */
bool radio_busy(void)
{
    return (!ready && port_ms() - start_ms < READY_MS) || sys_evt || ble_evt || zb_notify || zb_req;
}

/* A carrier on Bluetooth's channel 19 (2440 MHz), outside a window; whether ST's
 * BLE_Zigbee_RFD takes the test command is open. */
void radio_tone(bool on)
{
    if (!ready || link != NO_LINK || advertising || listening)
        return;
    (void)(on ? aci_hal_tone_start(19, 0) : aci_hal_tone_stop());
}

void radio_erase(bool on)
{
    if (ready)
        (void)SHCI_C2_FLASH_EraseActivity(on ? ERASE_ACTIVITY_ON : ERASE_ACTIVITY_OFF);
}
