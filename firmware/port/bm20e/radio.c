/* The radio of the BM20E's Zigbee program, on the nRF Connect SDK v3.4.2 with Nordic's Zigbee R23
 * add-on v2.0.0, whose manifest names that SDK. Bluetooth serves the phone's window (FRAMES.md,
 * window.c) through Zephyr's host on Nordic's SoftDevice Controller; Zigbee is a sleepy end device
 * with the clusters of a thermostat (PRINCIPLE.md, The network), as on the WB5MMG, through ZBOSS,
 * the add-on's stack. Both share the one radio through Nordic's MPSL, as the add-on's light switch
 * sample runs them with its overlay-multiprotocol_ble.conf, built there for the nRF54LM20A (its
 * sample.yaml). Thread's program with Matter has its own (radio_matter.cpp).
 *
 * The stacks run in Zephyr's threads of their own. ZBOSS's attributes are written in ZBOSS's
 * thread alone, the core's reports handed to it by zigbee_schedule_callback(); a gateway's write
 * is checked by the core in ZBOSS's thread, which takes the core from the main loop for it
 * (radio_core). ZBOSS keeps its own data in its partitions of the RRAM (boards/), so the port
 * keeps none of it. */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <ram_pwrdn.h>

#include <zboss_api.h>
#include <zboss_api_addons.h>
#include <zigbee/zigbee_app_utils.h>
#include <zb_nrf_platform.h>

#include "../port.h"
#include "../../core/cells.h"
#include "../../core/net.h"
#include "../../core/settings.h"
#include "radio.h"

/* --- Bluetooth: the advertising of the phone's window (window.c) ------------------------------ */

/* 80 to 100 ms by 0.625 ms, as on the WBA5MMG; the host refuses a second start (-EALREADY) and
 * takes a stop while none runs, and a link ends the advertising (subsys/bluetooth/host/adv.c). */
#define ADV_MIN 0x80u
#define ADV_MAX 0xA0u

void radio_advertise(bool on, const struct bt_data *ad, size_t n)
{
    if (on)
        (void)bt_le_adv_start(BT_LE_ADV_PARAM(BT_LE_ADV_OPT_CONN, ADV_MIN, ADV_MAX, NULL), ad, n,
                              NULL, 0);
    else
        (void)bt_le_adv_stop();
}

/* --- Bluetooth: a listener's advertisement (net.c) -------------------------------------------- */

/* Not connectable, every 100 ms, under the unit's identity address, which a listener knows the
 * unit by: without the option Zephyr advertises under a private address that changes
 * (bluetooth.h, BT_LE_ADV_OPT_USE_IDENTITY). Stopped by the main loop after 250 ms, which gives
 * three: one at the start and one 100 to 110 ms after each (the interval and the Core
 * Specification's delay of up to 10 ms). */
#define LISTEN_ADV 0xA0u
#define LISTEN_MS 250u

static bool listening;
static uint32_t listen_until;

static void listen_stop(void)
{
    if (listening) {
        (void)bt_le_adv_stop();
        listening = false;
    }
}

void radio_listener(const uint8_t *ad, unsigned n)
{
    static uint8_t raw[31];
    struct bt_data items[3];
    size_t k = 0;
    listen_stop();
    if (!ad || n > sizeof raw)
        return;
    memcpy(raw, ad, n);
    for (unsigned at = 0; k < ARRAY_SIZE(items) && at + 1u < n && raw[at] != 0
                          && at + 1u + raw[at] <= n; at += 1u + raw[at]) {
        items[k].type = raw[at + 1u];
        items[k].data_len = (uint8_t)(raw[at] - 1u);
        items[k].data = &raw[at + 2u];
        k++;
    }
    if (bt_le_adv_start(BT_LE_ADV_PARAM(BT_LE_ADV_OPT_USE_IDENTITY, LISTEN_ADV, LISTEN_ADV, NULL),
                        items, k, NULL, 0) != 0)
        return;
    listening = true;
    listen_until = port_ms() + LISTEN_MS;
}

void radio_listen_end(void)
{
    if (listening && (int32_t)(listen_until - port_ms()) > 0)
        k_msleep((int32_t)(listen_until - port_ms()));
    listen_stop();
}

/* --- Zigbee: a sleepy end device with a thermostat's clusters (PRINCIPLE.md, The network) ----- */

#define ENDPOINT 1u
#define POLL_MS 7500u          /* the unit asks its parent every 7.5 s */
#define REJOIN_MS 3600000u     /* a network lost is looked for again each hour: the port's own */
#define KNOWN_MS 5000u         /* ZBOSS's start and a leave's signal waited for no longer: the */
#define LEAVE_MS 5000u         /* port's own bounds */
#define SYS_MODE_OFF ZB_ZCL_THERMOSTAT_SYSTEM_MODE_OFF
#define SYS_MODE_COOL ZB_ZCL_THERMOSTAT_SYSTEM_MODE_COOL
#define SYS_MODE_HEAT ZB_ZCL_THERMOSTAT_SYSTEM_MODE_HEAT
#define RUNNING_HEAT 0x0001u
#define RUNNING_COOL 0x0002u
#define INT16_NONE (-0x8000)   /* the ZCL's invalid int16 */
#define UINT16_NONE 0xFFFF
#define THERM ZB_ZCL_CLUSTER_ID_THERMOSTAT
#define THERM_UI ZB_ZCL_CLUSTER_ID_THERMOSTAT_UI_CONFIG

static volatile bool joined, joining, kept;  /* written in ZBOSS's thread */
static volatile bool known;                  /* ZBOSS told whether it keeps a network */
static volatile bool leaving;                /* the unit's own leave asked, its signal awaited */
static volatile bool left_told;              /* the gateway's leave: the core told by the loop */
static uint32_t leave_until;
static atomic_t zb_up;                       /* ZBOSS's thread running */
static atomic_t pending;                     /* the items reported and not yet in the clusters */
static atomic_t apply_queued, switch_to;     /* switch_to: 2 on, 1 off, to a bound switch */
static int32_t held[NET_ITEMS];              /* the core's last report of each item */
static bool held_any[NET_ITEMS];
static bool own;                             /* the radio's own write, not a gateway's */
static uint32_t rejoin_at;

/* The attributes' values, as ZBOSS keeps them in the application's memory. Strings are the
 * ZCL's, their length first. */
static zb_uint8_t zcl_version = ZB_ZCL_VERSION;
static zb_uint8_t power_source = ZB_ZCL_BASIC_POWER_SOURCE_BATTERY;
static zb_char_t mfr_name[] = "\x0b" "Project-NIC";
static zb_char_t model_id[] = "\x08" "NIC-Agni";
static zb_uint16_t identify_time;
static zb_int16_t local_temp = INT16_NONE, cool_sp = 2600, heat_sp = 2000, min_heat = 700,
                  max_heat = 3000;  /* the ZCL's defaults until the core reports */
static zb_uint8_t control_seq = 0x04;  /* cooling and heating: the output chooses */
/* the snowflake: its temperature the unoccupied heating setpoint, its mode not occupied; the
 * cooling's limits the heating's; the week from Monday */
static zb_uint8_t occupancy = 1, start_of_week = ZB_ZCL_THERMOSTAT_START_OF_WEEK_MONDAY;
static zb_int16_t unocc_heat = 2000, min_cool = 700, max_cool = 3000;
/* the cells: the voltage at rest by 100 mV, the per cent by halves, AA, two, the alarm's state */
static zb_uint8_t batt_voltage = 0xFF, batt_pct = 0xFF, batt_quantity = 2,
                  batt_size = ZB_ZCL_POWER_CONFIG_BATTERY_SIZE_AA;
static zb_uint32_t batt_alarm;
static zb_uint8_t system_mode = SYS_MODE_HEAT, prog_mode, hold;
static zb_uint16_t hold_min = 120;  /* the raise's and the hold's time, minutes */
static zb_uint8_t weekly_transitions = 254, daily_transitions = PER_DAY;  /* PRINCIPLE.md */
static zb_uint16_t running_state;
static zb_uint8_t display_mode, keypad_lockout;
static zb_int16_t temp_value = INT16_NONE, temp_min = -4000, temp_max = 12500;
static zb_uint16_t rh_value = UINT16_NONE, rh_min = 0, rh_max = 10000;
/* the sensor's range, −40 to 125 °C and 0 to 100 % (Sensirion SHT4x V7.3), as on the WBA5MMG */
static zb_uint32_t time_utc;
static zb_uint8_t time_status;
static zb_int32_t time_zone;

#define A_RW (ZB_ZCL_ATTR_ACCESS_READ_WRITE | ZB_ZCL_ATTR_ACCESS_REPORTING)
#define A_RO ZB_ZCL_ATTR_ACCESS_READ_ONLY
#define A_W ZB_ZCL_ATTR_ACCESS_READ_WRITE  /* written, not reported */
#define A_RR (ZB_ZCL_ATTR_ACCESS_READ_ONLY | ZB_ZCL_ATTR_ACCESS_REPORTING)

ZB_ZCL_START_DECLARE_ATTRIB_LIST_CLUSTER_REVISION(basic_attrs, ZB_ZCL_BASIC)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_BASIC_ZCL_VERSION_ID, &zcl_version, ZB_ZCL_ATTR_TYPE_U8, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_BASIC_POWER_SOURCE_ID, &power_source,
                       ZB_ZCL_ATTR_TYPE_8BIT_ENUM, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, mfr_name,
                       ZB_ZCL_ATTR_TYPE_CHAR_STRING, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID, model_id,
                       ZB_ZCL_ATTR_TYPE_CHAR_STRING, A_RO)
ZB_ZCL_FINISH_DECLARE_ATTRIB_LIST;

ZB_ZCL_DECLARE_IDENTIFY_SERVER_ATTRIB_LIST(identify_attrs, &identify_time);

/* The cells, as on the WBA5MMG (ZCL revision 6, 3.3.2.2.3 and 3.3.2.2.4). */
ZB_ZCL_START_DECLARE_ATTRIB_LIST_CLUSTER_REVISION(power_attrs, ZB_ZCL_POWER_CONFIG)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_VOLTAGE_ID, &batt_voltage,
                       ZB_ZCL_ATTR_TYPE_U8, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_PERCENTAGE_REMAINING_ID, &batt_pct,
                       ZB_ZCL_ATTR_TYPE_U8, A_RR)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_SIZE_ID, &batt_size,
                       ZB_ZCL_ATTR_TYPE_8BIT_ENUM, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_QUANTITY_ID, &batt_quantity,
                       ZB_ZCL_ATTR_TYPE_U8, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_ALARM_STATE_ID, &batt_alarm,
                       ZB_ZCL_ATTR_TYPE_32BITMAP, A_RR)
ZB_ZCL_FINISH_DECLARE_ATTRIB_LIST;

ZB_ZCL_START_DECLARE_ATTRIB_LIST_CLUSTER_REVISION(temp_attrs, ZB_ZCL_TEMP_MEASUREMENT)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID, &temp_value, ZB_ZCL_ATTR_TYPE_S16,
                       A_RR)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_TEMP_MEASUREMENT_MIN_VALUE_ID, &temp_min, ZB_ZCL_ATTR_TYPE_S16,
                       A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_TEMP_MEASUREMENT_MAX_VALUE_ID, &temp_max, ZB_ZCL_ATTR_TYPE_S16,
                       A_RO)
ZB_ZCL_FINISH_DECLARE_ATTRIB_LIST;

ZB_ZCL_START_DECLARE_ATTRIB_LIST_CLUSTER_REVISION(rh_attrs, ZB_ZCL_WATER_CONTENT_MEASUREMENT)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID, &rh_value,
                       ZB_ZCL_ATTR_TYPE_U16, A_RR)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_MIN_VALUE_ID, &rh_min,
                       ZB_ZCL_ATTR_TYPE_U16, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_MAX_VALUE_ID, &rh_max,
                       ZB_ZCL_ATTR_TYPE_U16, A_RO)
ZB_ZCL_FINISH_DECLARE_ATTRIB_LIST;

ZB_ZCL_START_DECLARE_ATTRIB_LIST_CLUSTER_REVISION(therm_attrs, ZB_ZCL_THERMOSTAT)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_LOCAL_TEMPERATURE_ID, &local_temp,
                       ZB_ZCL_ATTR_TYPE_S16, A_RR)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_OCCUPIED_COOLING_SETPOINT_ID, &cool_sp,
                       ZB_ZCL_ATTR_TYPE_S16, A_RW)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_OCCUPIED_HEATING_SETPOINT_ID, &heat_sp,
                       ZB_ZCL_ATTR_TYPE_S16, A_RW)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_MIN_HEAT_SETPOINT_LIMIT_ID, &min_heat,
                       ZB_ZCL_ATTR_TYPE_S16, A_RW)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_MAX_HEAT_SETPOINT_LIMIT_ID, &max_heat,
                       ZB_ZCL_ATTR_TYPE_S16, A_RW)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_CONTROL_SEQUENCE_OF_OPERATION_ID, &control_seq,
                       ZB_ZCL_ATTR_TYPE_8BIT_ENUM, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_SYSTEM_MODE_ID, &system_mode,
                       ZB_ZCL_ATTR_TYPE_8BIT_ENUM, A_RW)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_NUMBER_OF_WEEKLY_TRANSITIONS_ID, &weekly_transitions,
                       ZB_ZCL_ATTR_TYPE_U8, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_NUMBER_OF_DAILY_TRANSITIONS_ID, &daily_transitions,
                       ZB_ZCL_ATTR_TYPE_U8, A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_THERMOSTAT_PROGRAMMING_OPERATION_MODE_ID, &prog_mode,
                       ZB_ZCL_ATTR_TYPE_8BITMAP, A_RW)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_TEMPERATURE_SETPOINT_HOLD_ID, &hold,
                       ZB_ZCL_ATTR_TYPE_8BIT_ENUM, A_RW)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_TEMPERATURE_SETPOINT_HOLD_DURATION_ID, &hold_min,
                       ZB_ZCL_ATTR_TYPE_U16, A_RW)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_THERMOSTAT_RUNNING_STATE_ID, &running_state,
                       ZB_ZCL_ATTR_TYPE_16BITMAP, A_RR)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_OCCUPANCY_ID, &occupancy, ZB_ZCL_ATTR_TYPE_8BITMAP,
                       A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_UNOCCUPIED_HEATING_SETPOINT_ID, &unocc_heat,
                       ZB_ZCL_ATTR_TYPE_S16, A_W)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_MIN_COOL_SETPOINT_LIMIT_ID, &min_cool,
                       ZB_ZCL_ATTR_TYPE_S16, A_W)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_MAX_COOL_SETPOINT_LIMIT_ID, &max_cool,
                       ZB_ZCL_ATTR_TYPE_S16, A_W)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_START_OF_WEEK_ID, &start_of_week,
                       ZB_ZCL_ATTR_TYPE_8BIT_ENUM, A_RO)
ZB_ZCL_FINISH_DECLARE_ATTRIB_LIST;

ZB_ZCL_START_DECLARE_ATTRIB_LIST_CLUSTER_REVISION(ui_attrs, ZB_ZCL_THERMOSTAT_UI_CONFIG)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_UI_CONFIG_TEMPERATURE_DISPLAY_MODE_ID, &display_mode,
                       ZB_ZCL_ATTR_TYPE_8BIT_ENUM, A_RW)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_THERMOSTAT_UI_CONFIG_KEYPAD_LOCKOUT_ID, &keypad_lockout,
                       ZB_ZCL_ATTR_TYPE_8BIT_ENUM, A_RW)
ZB_ZCL_FINISH_DECLARE_ATTRIB_LIST;

ZB_ZCL_START_DECLARE_ATTRIB_LIST_CLUSTER_REVISION(time_attrs, ZB_ZCL_TIME)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_TIME_TIME_ID, &time_utc, ZB_ZCL_ATTR_TYPE_UTC_TIME,
                       ZB_ZCL_ATTR_ACCESS_READ_WRITE)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_TIME_TIME_STATUS_ID, &time_status, ZB_ZCL_ATTR_TYPE_8BITMAP,
                       A_RO)
ZB_ZCL_SET_ATTR_DESC_M(ZB_ZCL_ATTR_TIME_TIME_ZONE_ID, &time_zone, ZB_ZCL_ATTR_TYPE_S32, A_RW)
ZB_ZCL_FINISH_DECLARE_ATTRIB_LIST;

ZB_ZCL_DECLARE_ON_OFF_CLIENT_ATTRIB_LIST(onoff_attrs);

/* The cluster's name pasted here, as ZBOSS's macro pastes its identifier. */
#define CLUSTER(name, attrs, role)                                                         \
    ZB_ZCL_CLUSTER_DESC(ZB_ZCL_CLUSTER_ID_##name, ZB_ZCL_ARRAY_SIZE(attrs, zb_zcl_attr_t), \
                        (attrs), role, ZB_ZCL_MANUF_CODE_INVALID)
static zb_zcl_cluster_desc_t clusters[] = {
    CLUSTER(BASIC, basic_attrs, ZB_ZCL_CLUSTER_SERVER_ROLE),
    CLUSTER(IDENTIFY, identify_attrs, ZB_ZCL_CLUSTER_SERVER_ROLE),
    CLUSTER(POWER_CONFIG, power_attrs, ZB_ZCL_CLUSTER_SERVER_ROLE),
    CLUSTER(TEMP_MEASUREMENT, temp_attrs, ZB_ZCL_CLUSTER_SERVER_ROLE),
    CLUSTER(REL_HUMIDITY_MEASUREMENT, rh_attrs, ZB_ZCL_CLUSTER_SERVER_ROLE),
    CLUSTER(THERMOSTAT, therm_attrs, ZB_ZCL_CLUSTER_SERVER_ROLE),
    CLUSTER(THERMOSTAT_UI_CONFIG, ui_attrs, ZB_ZCL_CLUSTER_SERVER_ROLE),
    CLUSTER(TIME, time_attrs, ZB_ZCL_CLUSTER_SERVER_ROLE),
    CLUSTER(ON_OFF, onoff_attrs, ZB_ZCL_CLUSTER_CLIENT_ROLE),
};

#define REPORTS 16  /* attributes reported at once: the reportable ones, 15, and spare */
ZB_DECLARE_SIMPLE_DESC(8, 1);  /* clusters in and out, as numbers: ZBOSS pastes them */
ZB_AF_SIMPLE_DESC_TYPE(8, 1) simple_desc = {
    ENDPOINT, ZB_AF_HA_PROFILE_ID, ZB_HA_THERMOSTAT_DEVICE_ID, ZB_HA_DEVICE_VER_THERMOSTAT, 0,
    8, 1,
    {ZB_ZCL_CLUSTER_ID_BASIC, ZB_ZCL_CLUSTER_ID_IDENTIFY, ZB_ZCL_CLUSTER_ID_POWER_CONFIG,
     ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT, ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
     ZB_ZCL_CLUSTER_ID_THERMOSTAT, ZB_ZCL_CLUSTER_ID_THERMOSTAT_UI_CONFIG, ZB_ZCL_CLUSTER_ID_TIME,
     ZB_ZCL_CLUSTER_ID_ON_OFF}};
ZBOSS_DEVICE_DECLARE_REPORTING_CTX(reporting, REPORTS);
ZB_AF_DECLARE_ENDPOINT_DESC(agni_ep, ENDPOINT, ZB_AF_HA_PROFILE_ID, 0, NULL,
                            ZB_ZCL_ARRAY_SIZE(clusters, zb_zcl_cluster_desc_t), clusters,
                            (zb_af_simple_desc_1_1_t *)&simple_desc, REPORTS, reporting, 0, NULL);
ZBOSS_DECLARE_DEVICE_CTX_1_EP(agni_ctx, agni_ep);

/* The radio's own writes of its attributes, in ZBOSS's thread. */
static void set_attr(zb_uint16_t cluster, zb_uint16_t id, const void *v)
{
    own = true;
    (void)zb_zcl_set_attr_val(ENDPOINT, cluster, ZB_ZCL_CLUSTER_SERVER_ROLE, id, (zb_uint8_t *)v,
                              ZB_FALSE);
    own = false;
}

static void s16(zb_uint16_t cluster, zb_uint16_t id, int32_t v)
{
    const zb_int16_t x = (zb_int16_t)v;
    set_attr(cluster, id, &x);
}

static void u16(zb_uint16_t cluster, zb_uint16_t id, int32_t v)
{
    const zb_uint16_t x = (zb_uint16_t)v;
    set_attr(cluster, id, &x);
}

static void u8(zb_uint16_t cluster, zb_uint16_t id, int32_t v)
{
    const zb_uint8_t x = (zb_uint8_t)v;
    set_attr(cluster, id, &x);
}

static void u32(zb_uint16_t cluster, zb_uint16_t id, uint32_t v)
{
    const zb_uint32_t x = v;
    set_attr(cluster, id, &x);
}

static void s32(zb_uint16_t cluster, zb_uint16_t id, int32_t v)
{
    const zb_int32_t x = v;
    set_attr(cluster, id, &x);
}

static bool cooling(void) { return held_any[NET_OUTPUT] && held[NET_OUTPUT] == OUTPUT_COOLING; }

/* The core's report into the clusters, as on the WBA5MMG (PRINCIPLE.md, The network). */
static void apply(net_item_t item, int32_t v)
{
    switch (item) {
    case NET_ROOM:
        s16(THERM, ZB_ZCL_ATTR_THERMOSTAT_LOCAL_TEMPERATURE_ID, v == NET_NONE ? INT16_NONE : v);
        s16(ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT, ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID,
            v == NET_NONE ? INT16_NONE : v);
        break;
    case NET_HUMIDITY:
        u16(ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
            ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID, v == NET_NONE ? UINT16_NONE : v);
        break;
    case NET_HEATING:
        u16(THERM, ZB_ZCL_ATTR_THERMOSTAT_THERMOSTAT_RUNNING_STATE_ID,
            v ? (cooling() ? RUNNING_COOL : RUNNING_HEAT) : 0);
        break;
    case NET_SET:
        s16(THERM, cooling() ? ZB_ZCL_ATTR_THERMOSTAT_OCCUPIED_COOLING_SETPOINT_ID
                             : ZB_ZCL_ATTR_THERMOSTAT_OCCUPIED_HEATING_SETPOINT_ID, v);
        break;
    case NET_SCHEDULE:
        u8(THERM, ZB_ZCL_ATTR_THERMOSTAT_THERMOSTAT_PROGRAMMING_OPERATION_MODE_ID, v & 1);
        break;
    case NET_HOLD: u8(THERM, ZB_ZCL_ATTR_THERMOSTAT_TEMPERATURE_SETPOINT_HOLD_ID, v & 1); break;
    case NET_HOLD_MIN:
        u16(THERM, ZB_ZCL_ATTR_THERMOSTAT_TEMPERATURE_SETPOINT_HOLD_DURATION_ID, v);
        break;
    case NET_LOWEST:  /* one pair of limits, the heating's and the cooling's alike */
        s16(THERM, ZB_ZCL_ATTR_THERMOSTAT_MIN_HEAT_SETPOINT_LIMIT_ID, v);
        s16(THERM, ZB_ZCL_ATTR_THERMOSTAT_MIN_COOL_SETPOINT_LIMIT_ID, v);
        break;
    case NET_HIGHEST:
        s16(THERM, ZB_ZCL_ATTR_THERMOSTAT_MAX_HEAT_SETPOINT_LIMIT_ID, v);
        s16(THERM, ZB_ZCL_ATTR_THERMOSTAT_MAX_COOL_SETPOINT_LIMIT_ID, v);
        break;
    case NET_SNOWFLAKE:
        s16(THERM, ZB_ZCL_ATTR_THERMOSTAT_UNOCCUPIED_HEATING_SETPOINT_ID, v);
        break;
    case NET_OCCUPIED: u8(THERM, ZB_ZCL_ATTR_THERMOSTAT_OCCUPANCY_ID, v & 1); break;
    case NET_CELLS:  /* the alarm's state: bit 1 from weak down, bit 0 too when empty or bad */
        u32(ZB_ZCL_CLUSTER_ID_POWER_CONFIG, ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_ALARM_STATE_ID,
            v >= (int32_t)CELLS_EMPTY ? 3u : v == (int32_t)CELLS_WEAK ? 2u : 0u);
        break;
    case NET_CELLS_MV:
        u8(ZB_ZCL_CLUSTER_ID_POWER_CONFIG, ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_VOLTAGE_ID,
           (v + 50) / 100);
        break;
    case NET_CELLS_PCT:
        u8(ZB_ZCL_CLUSTER_ID_POWER_CONFIG,
           ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_PERCENTAGE_REMAINING_ID, v * 2);
        break;
    case NET_RIGHTS: u8(THERM_UI, ZB_ZCL_ATTR_THERMOSTAT_UI_CONFIG_KEYPAD_LOCKOUT_ID, v); break;
    case NET_UNITS:
        u8(THERM_UI, ZB_ZCL_ATTR_THERMOSTAT_UI_CONFIG_TEMPERATURE_DISPLAY_MODE_ID, v);
        break;
    case NET_ZONE: s32(ZB_ZCL_CLUSTER_ID_TIME, ZB_ZCL_ATTR_TIME_TIME_ZONE_ID, v * 3600); break;
    case NET_OUTPUT:  /* the thermometer reads Off: its output never switches */
        u8(THERM, ZB_ZCL_ATTR_THERMOSTAT_SYSTEM_MODE_ID,
           v == OUTPUT_HEATING   ? SYS_MODE_HEAT
           : v == OUTPUT_COOLING ? SYS_MODE_COOL
                                 : SYS_MODE_OFF);
        break;
    default: break;
    }
}

/* On or Off to a bound switch, for direct binding: to the binding table's devices. */
static void send_on_off(zb_cb_param_t param)
{
    const zb_bufid_t buf = ZB_UNPACK_BUF_REF(param);
    const zb_uint16_t cmd = ZB_UNPACK_USER_PARAM(param);
    if (!buf) {
        (void)zb_buf_get_out_delayed_ext(send_on_off, cmd, 0);
        return;
    }
    static const zb_addr_u none;  /* by the binding table */
    ZB_ZCL_ON_OFF_SEND_REQ(buf, none, ZB_APS_ADDR_MODE_DST_ADDR_ENDP_NOT_PRESENT, 0, ENDPOINT,
                           ZB_AF_HA_PROFILE_ID, ZB_ZCL_DISABLE_DEFAULT_RESPONSE, cmd, NULL);
}

/* In ZBOSS's thread: the items reported since, into the clusters. */
static void apply_pending(zb_cb_param_t unused)
{
    (void)unused;
    (void)atomic_clear(&apply_queued);
    const atomic_val_t p = atomic_clear(&pending);
    for (unsigned k = 0; k < NET_ITEMS; k++)
        if (p >> k & 1)
            apply((net_item_t)k, held[k]);
    const atomic_val_t s = atomic_clear(&switch_to);
    if (s && joined)
        (void)zb_buf_get_out_delayed_ext(send_on_off,
                                         s == 2 ? ZB_ZCL_CMD_ON_OFF_ON_ID
                                                : ZB_ZCL_CMD_ON_OFF_OFF_ID,
                                         0);
}

void port_report(net_item_t item, int32_t value)
{
    if ((unsigned)item >= NET_ITEMS)
        return;
    const bool was = held_any[item] && held[item] != 0;
    held[item] = value;
    held_any[item] = true;
    atomic_or(&pending, (atomic_val_t)1 << item);
    if (item == NET_HEATING && (value != 0) != was)
        atomic_set(&switch_to, value ? 2 : 1);
    if (atomic_get(&zb_up) && atomic_cas(&apply_queued, 0, 1)
        && zigbee_schedule_callback(apply_pending, 0) != RET_OK)
        (void)atomic_clear(&apply_queued);
}

/* A gateway's write: true where the core takes it, as on the WBA5MMG. */
static bool from_gateway(zb_uint16_t cluster, zb_uint16_t id, int32_t v, int32_t *stored)
{
    *stored = v;
    if (cluster == THERM) {
        switch (id) {
        case ZB_ZCL_ATTR_THERMOSTAT_OCCUPIED_HEATING_SETPOINT_ID:
            return !cooling() && net_write(NET_SET, v);
        case ZB_ZCL_ATTR_THERMOSTAT_OCCUPIED_COOLING_SETPOINT_ID:
            return cooling() && net_write(NET_SET, v);
        case ZB_ZCL_ATTR_THERMOSTAT_MIN_HEAT_SETPOINT_LIMIT_ID:
        case ZB_ZCL_ATTR_THERMOSTAT_MIN_COOL_SETPOINT_LIMIT_ID: return net_write(NET_LOWEST, v);
        case ZB_ZCL_ATTR_THERMOSTAT_MAX_HEAT_SETPOINT_LIMIT_ID:
        case ZB_ZCL_ATTR_THERMOSTAT_MAX_COOL_SETPOINT_LIMIT_ID: return net_write(NET_HIGHEST, v);
        case ZB_ZCL_ATTR_THERMOSTAT_UNOCCUPIED_HEATING_SETPOINT_ID:
            return net_write(NET_SNOWFLAKE, v);
        case ZB_ZCL_ATTR_THERMOSTAT_SYSTEM_MODE_ID:
            return (v == SYS_MODE_HEAT && net_write(NET_OUTPUT, OUTPUT_HEATING))
                || (v == SYS_MODE_COOL && net_write(NET_OUTPUT, OUTPUT_COOLING));
        case ZB_ZCL_ATTR_THERMOSTAT_THERMOSTAT_PROGRAMMING_OPERATION_MODE_ID:
            *stored = v & 1;  /* bits 1 and 2 not used, read 0 */
            return net_write(NET_SCHEDULE, v & 1);
        case ZB_ZCL_ATTR_THERMOSTAT_TEMPERATURE_SETPOINT_HOLD_ID: return net_write(NET_HOLD, v);
        case ZB_ZCL_ATTR_THERMOSTAT_TEMPERATURE_SETPOINT_HOLD_DURATION_ID:
            return net_write(NET_HOLD_MIN, v);
        default: return false;
        }
    }
    if (cluster == THERM_UI)
        return net_write(id == ZB_ZCL_ATTR_THERMOSTAT_UI_CONFIG_TEMPERATURE_DISPLAY_MODE_ID
                             ? NET_UNITS : NET_RIGHTS, v);
    if (cluster == ZB_ZCL_CLUSTER_ID_TIME && id == ZB_ZCL_ATTR_TIME_TIME_ZONE_ID)
        return v % 3600 == 0 && net_write(NET_ZONE, v / 3600);
    if (cluster == ZB_ZCL_CLUSTER_ID_TIME && id == ZB_ZCL_ATTR_TIME_TIME_ID)
        return net_write(NET_TIME, v);
    return false;
}

/* ZBOSS's check of a written value (ZB_ZCL_CHECK_ATTR_VALUE_CB), in its thread: the core's word
 * on each attribute the gateway may write, RET_IGNORE leaving the rest to ZBOSS's own checks. */
static zb_ret_t check(zb_uint16_t cluster, zb_uint8_t role, zb_uint8_t ep, zb_uint16_t id,
                      zb_uint8_t *value)
{
    if (own)
        return RET_OK;
    if (ep != ENDPOINT || role != ZB_ZCL_CLUSTER_SERVER_ROLE
        || (cluster != THERM && cluster != THERM_UI && cluster != ZB_ZCL_CLUSTER_ID_TIME))
        return RET_IGNORE;
    const bool wide = cluster == ZB_ZCL_CLUSTER_ID_TIME;
    const bool word = cluster == THERM && id != ZB_ZCL_ATTR_THERMOSTAT_SYSTEM_MODE_ID
                   && id != ZB_ZCL_ATTR_THERMOSTAT_THERMOSTAT_PROGRAMMING_OPERATION_MODE_ID
                   && id != ZB_ZCL_ATTR_THERMOSTAT_TEMPERATURE_SETPOINT_HOLD_ID;
    int32_t v = wide ? (int32_t)((uint32_t)value[0] | (uint32_t)value[1] << 8
                                 | (uint32_t)value[2] << 16 | (uint32_t)value[3] << 24)
              : word ? (int16_t)(value[0] | value[1] << 8)
                     : value[0];
    radio_core(true);
    const bool ok = from_gateway(cluster, id, v, &v);
    radio_core(false);
    if (!ok)
        return RET_ERROR;
    if (!wide && !word)
        value[0] = (zb_uint8_t)v;
    port_kick();
    return RET_OK;
}

/* The weekly schedule as Z, as on the WBA5MMG: a day's transitions, the heating or the cooling
 * setpoint by the output; the ZCL's days from Sunday, the core's from Monday. ZBOSS would keep the
 * schedule in a table of its own and run it; the endpoint's handler takes these commands first. */
static uint8_t to_core(uint8_t zcl) { return (uint8_t)((zcl >> 1 & 0x3Fu) | (zcl & 1u) << 6); }

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static zb_uint8_t set_weekly(zb_bufid_t buf)
{
    const uint8_t *p = zb_buf_begin(buf);
    const zb_uint_t len = zb_buf_len(buf);
    if (len < 3u)
        return ZB_ZCL_STATUS_INVALID_FIELD;
    const uint8_t n = p[0], days = p[1], mode = p[2];
    const bool heat = mode & ZB_ZCL_THERMOSTAT_WEEKLY_SCHEDULE_MODE_FOR_SEQ_HEAT;
    const bool cool = mode & ZB_ZCL_THERMOSTAT_WEEKLY_SCHEDULE_MODE_FOR_SEQ_COOL;
    const unsigned each = 2u + 2u * heat + 2u * cool;
    if (n > ZB_ZCL_THERMOSTAT_WEEKLY_SCHEDULE_MAX_NUM_OF_TRANSITIONS || !(heat || cool)
        || len < 3u + n * each)
        return ZB_ZCL_STATUS_INVALID_FIELD;
    change_t ch[ZB_ZCL_THERMOSTAT_WEEKLY_SCHEDULE_MAX_NUM_OF_TRANSITIONS];
    for (unsigned k = 0; k < n; k++) {
        const uint8_t *t = &p[3u + k * each];
        ch[k].minute = le16(t);
        ch[k].value = (int16_t)le16(&t[2]);  /* the heating one where it comes, else the cooling */
    }
    radio_core(true);
    const bool ok = net_schedule(to_core(days), n, ch);
    radio_core(false);
    port_kick();
    return ok ? ZB_ZCL_STATUS_SUCCESS : ZB_ZCL_STATUS_INVALID_VALUE;
}

/* Setpoint Raise/Lower, as on the WBA5MMG (ZCL revision 6, 6.3.2.3.1): the set temperature moved
 * by the amount, in 0.1 C, where the mode names the setpoint in use, 0 heating or 1 cooling, or
 * both, 2; taken as a write of it is, while the gateway's program runs. */
static zb_uint8_t raise_lower(zb_bufid_t buf)
{
    const uint8_t *p = zb_buf_begin(buf);
    if (zb_buf_len(buf) < 2u)
        return ZB_ZCL_STATUS_INVALID_FIELD;
    const uint8_t mode = p[0];
    const int8_t amount = (int8_t)p[1];
    radio_core(true);
    const bool ok = held_any[NET_SET] && mode <= 2u && (mode == 2u || (mode == 1u) == cooling())
                 && net_write(NET_SET, held[NET_SET] + amount * 10);
    radio_core(false);
    port_kick();
    return ok ? ZB_ZCL_STATUS_SUCCESS : ZB_ZCL_STATUS_INVALID_VALUE;
}

/* Each day asked answered by itself, its changes ten to a response, each in a buffer of its own;
 * where ZBOSS has no buffer left, the rest is not sent. */
static void get_weekly(zb_bufid_t buf, const zb_zcl_parsed_hdr_t *h)
{
    const uint8_t *p = zb_buf_begin(buf);
    if (zb_buf_len(buf) < 2u)
        return;
    const uint8_t days = p[0];
    radio_core(true);
    const program_t *z = net_z();
    const bool cool = cooling();
    const zb_uint8_t mode = cool ? ZB_ZCL_THERMOSTAT_WEEKLY_SCHEDULE_MODE_FOR_SEQ_COOL
                                 : ZB_ZCL_THERMOSTAT_WEEKLY_SCHEDULE_MODE_FOR_SEQ_HEAT;
    for (unsigned zd = 0; zd < 7; zd++) {
        if (!(days >> zd & 1u))
            continue;
        const unsigned d = (zd + 6u) % 7u;  /* Sunday is the core's day 6 */
        unsigned k = 0;
        do {
            unsigned n = 0;
            while (k + n < PER_DAY && z->day[d][k + n].minute != CHANGE_NONE
                   && n < ZB_ZCL_THERMOSTAT_WEEKLY_SCHEDULE_MAX_NUM_OF_TRANSITIONS)
                n++;
            const zb_bufid_t out = zb_buf_get_out();
            if (!out)
                break;
            zb_uint8_t *ptr;
            ZB_ZCL_THERMOSTAT_INIT_GET_WEEKLY_SCHEDULE_RESP(out, ptr, h->seq_number, n,
                                                            (zb_uint8_t)(1u << zd), mode);
            for (unsigned j = 0; j < n; j++, k++)
                ZB_ZCL_THERMOSTAT_ADD_VALUE_WEEKLY_SCHEDULE(ptr, mode, z->day[d][k].minute,
                                                           z->day[d][k].value,
                                                           z->day[d][k].value);
            ZB_ZCL_THERMOSTAT_SEND_GET_WEEKLY_SCHEDULE_RESP(
                out, ptr, ZB_ZCL_PARSED_HDR_SHORT_DATA(h).source.u.short_addr,
                ZB_APS_ADDR_MODE_16_ENDP_PRESENT, ZB_ZCL_PARSED_HDR_SHORT_DATA(h).src_endpoint,
                ZB_ZCL_PARSED_HDR_SHORT_DATA(h).dst_endpoint, h->profile_id, NULL);
        } while (k < PER_DAY && z->day[d][k].minute != CHANGE_NONE);
    }
    radio_core(false);
}

/* The gateway's Identify, as Nordic's light switch takes it: ZBOSS's call with a parameter at the
 * start and 0 at the stop, in its thread; the display blinks for IdentifyTime (ui_identify). */
static void identify_cb(zb_cb_param_t param)
{
    radio_core(true);
    (void)net_write(NET_IDENTIFY, param ? identify_time : 0);
    radio_core(false);
    port_kick();
}

/* The endpoint's handler, before ZBOSS's own: the weekly schedule's commands, and the clock read
 * into the Time attribute before a read of it is answered. ZB_TRUE where the command is taken. */
static zb_uint8_t ep_handler(zb_cb_param_t param)
{
    const zb_bufid_t buf = (zb_bufid_t)param;
    zb_zcl_parsed_hdr_t h;
    ZB_ZCL_COPY_PARSED_HEADER(buf, &h);
    if (h.cluster_id == ZB_ZCL_CLUSTER_ID_TIME && h.is_common_command
        && h.cmd_id == ZB_ZCL_CMD_READ_ATTRIB) {
        radio_core(true);
        const uint32_t now = port_clock();
        radio_core(false);
        set_attr(ZB_ZCL_CLUSTER_ID_TIME, ZB_ZCL_ATTR_TIME_TIME_ID, &now);
        return ZB_FALSE;
    }
    if (h.cluster_id != THERM || h.is_common_command
        || h.cmd_direction != ZB_ZCL_FRAME_DIRECTION_TO_SRV)
        return ZB_FALSE;
    switch (h.cmd_id) {
    case ZB_ZCL_CMD_THERMOSTAT_SET_WEEKLY_SCHEDULE:
        ZB_ZCL_PROCESS_COMMAND_FINISH(buf, &h, set_weekly(buf));
        return ZB_TRUE;
    case ZB_ZCL_CMD_THERMOSTAT_GET_WEEKLY_SCHEDULE:
        get_weekly(buf, &h);
        zb_buf_free(buf);
        return ZB_TRUE;
    case ZB_ZCL_CMD_THERMOSTAT_CLEAR_WEEKLY_SCHEDULE:
        radio_core(true);
        net_schedule_clear();
        radio_core(false);
        ZB_ZCL_PROCESS_COMMAND_FINISH(buf, &h, ZB_ZCL_STATUS_SUCCESS);
        return ZB_TRUE;
    case ZB_ZCL_CMD_THERMOSTAT_SETPOINT_RAISE_LOWER:
        ZB_ZCL_PROCESS_COMMAND_FINISH(buf, &h, raise_lower(buf));
        return ZB_TRUE;
    default: return ZB_FALSE;
    }
}

/* ZBOSS's signals, in its thread. The unit joins only at the menu's asking: a start with no
 * network kept looks for none, and a leave asked by the gateway is not followed by a search. A
 * kept network is rejoined at a start and, where it was lost, by the add-on's own procedure;
 * the rest is the add-on's default handling. */
void zboss_signal_handler(zb_cb_param_t param)
{
    const zb_bufid_t buf = (zb_bufid_t)param;
    zb_zdo_app_signal_hdr_t *sh = NULL;
    const zb_zdo_app_signal_type_t sig = zb_get_app_signal(buf, &sh);
    const zb_ret_t status = ZB_GET_APP_SIGNAL_STATUS(buf);
    switch (sig) {
    case ZB_ZDO_SIGNAL_SKIP_STARTUP:
        ZB_ZCL_CHECK_ATTR_VALUE_CB(check);
        atomic_set(&zb_up, 1);
        apply_pending(0);
        (void)zigbee_default_signal_handler(buf);  /* its BDB initialization */
        break;
    case ZB_BDB_SIGNAL_DEVICE_FIRST_START:
        joining = false;
        known = true;
        break;
    case ZB_BDB_SIGNAL_DEVICE_REBOOT:
    case ZB_BDB_SIGNAL_STEERING:
        (void)zigbee_default_signal_handler(buf);
        joining = false;
        joined = status == RET_OK && ZB_JOINED();
        if (sig == ZB_BDB_SIGNAL_DEVICE_REBOOT || joined)
            kept = true;
        known = true;
        if (joined) {
            zb_zdo_pim_set_long_poll_interval(POLL_MS);
            for (unsigned k = 0; k < NET_ITEMS; k++)
                if (held_any[k])
                    apply((net_item_t)k, held[k]);
        }
        break;
    case ZB_ZDO_SIGNAL_LEAVE: {
        const zb_zdo_signal_leave_params_t *lp =
            ZB_ZDO_SIGNAL_GET_PARAMS(sh, zb_zdo_signal_leave_params_t);
        joined = false;
        if (status == RET_OK && sh && lp->leave_type == ZB_NWK_LEAVE_TYPE_REJOIN)
            (void)zigbee_default_signal_handler(buf);
        else {
            kept = false;  /* taken off the network: joined again from the menu */
            if (!leaving) {  /* by the gateway: the core told from the main loop */
                left_told = true;
                port_kick();
            }
            leaving = false;
        }
        break;
    }
    default: (void)zigbee_default_signal_handler(buf); break;
    }
    if (buf)
        zb_buf_free(buf);
}

bool port_network_joined(void) { return joined; }

/* Zigbee joins with its default link key (PRINCIPLE.md): no setup code. */
bool port_network_code(const char **qr, const char **manual)
{
    (void)qr;
    (void)manual;
    return false;
}

static void steer(zb_cb_param_t unused)
{
    (void)unused;
    joining = bdb_start_top_level_commissioning(ZB_BDB_NETWORK_STEERING);
}

/* The menu's joining: any channel (prj.conf), the Home Automation link key ZBOSS takes by
 * default, an end device asleep between its polls. */
void port_network_join(void)
{
    if (!atomic_get(&zb_up) || joining)
        return;
    joining = true;
    if (zigbee_schedule_callback(steer, 0) != RET_OK)
        joining = false;
}

/* ZBOSS writes its own data to its partition as it changes; nothing is kept by the port. */
void port_network_keep(void) {}

/* The unit leaves: ZBOSS's reset by a local action, which sends the leave, clears its kept data
 * and ends with the leave's signal (zboss_api_bdb.h); a joining under way is cancelled by it.
 * Before ZBOSS is up nothing is done here: a network it then tells of is left by the main loop
 * (port.c, programs_check), as after a factory reset with the front off. */
static void leave_now(zb_cb_param_t unused)
{
    (void)unused;
    zb_bdb_reset_via_local_action(0);
}

void port_network_leave(void)
{
    if (!atomic_get(&zb_up) || leaving || !(kept || joined || joining))
        return;
    leaving = true;
    leave_until = port_ms() + LEAVE_MS;
    joined = false;
    if (zigbee_schedule_callback(leave_now, 0) != RET_OK)
        leaving = false;
}

enum radio_net radio_net(void)
{
    const uint32_t now = port_ms();
    if (leaving && (int32_t)(now - leave_until) >= 0)
        leaving = kept = false;  /* no signal came: taken as left */
    if (leaving || (!known && now < KNOWN_MS))
        return RADIO_NET_WAIT;
    return kept ? RADIO_NET_KEPT : RADIO_NET_NONE;
}

/* --- the port's calls ---------------------------------------------------------------------- */

/* Bluetooth's host, then ZBOSS: the end device's timeout of 256 minutes and its sleep, the
 * endpoint and its handler, then ZBOSS's thread, as the add-on's light switch starts them. The
 * RAM the program does not use is powered down, as there (ram_pwrdn.h). */
void radio_start(void)
{
    for (unsigned k = 0; k < NET_ITEMS; k++)
        held[k] = NET_NONE;
    if (bt_enable(NULL) == 0)
        window_start();
    zb_set_ed_timeout(ED_AGING_TIMEOUT_256MIN);
    zigbee_configure_sleepy_behavior(true);
    ZB_AF_REGISTER_DEVICE_CTX(&agni_ctx);
    ZB_AF_SET_ENDPOINT_HANDLER(ENDPOINT, ep_handler);
    ZB_AF_SET_IDENTIFY_NOTIFICATION_HANDLER(ENDPOINT, identify_cb);
    zigbee_enable();
    power_down_unused_ram();
    rejoin_at = port_ms() + REJOIN_MS;
}

/* The phone's events; and a kept network lost, looked for again each hour where the add-on's own
 * search gave up, so that the unit rejoins by itself (PRINCIPLE.md, The network). */
void radio_poll(void)
{
    window_events();
    if (left_told) {
        left_told = false;
        net_left();
    }
    const uint32_t now = port_ms();
    if (listening && (int32_t)(now - listen_until) >= 0)
        listen_stop();
    if ((int32_t)(now - rejoin_at) >= 0) {
        rejoin_at = now + REJOIN_MS;
        if (kept && !joined && !joining)
            user_input_indicate();
    }
}

/* The main loop's tick looks at the hour's search; a listener's advertisement ends on time. */
uint32_t radio_due(uint32_t now)
{
    return !listening ? UINT32_MAX : (int32_t)(listen_until - now) > 0 ? listen_until - now : 0u;
}

/* No carrier yet: ZBOSS holds the 802.15.4 radio, and a carrier beside it is open (BM20E.md). */
void radio_tone(bool on) { (void)on; }
