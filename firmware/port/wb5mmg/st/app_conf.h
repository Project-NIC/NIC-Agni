/* The configuration that ST's STM32_WPAN (v1.25.0) asks of the program, for NIC-Agni; the values
 * of the radio's buffers and of Bluetooth as ST's example BLE_Zigbee_Dyn_SED sets them. */
#ifndef APP_CONF_H
#define APP_CONF_H

#include "hw.h"
#include "stm32wbxx.h"

#define CFG_OTP_BASE_ADDRESS OTP_AREA_BASE
#define CFG_OTP_END_ADRESS OTP_AREA_END_ADDR

#define CFG_DEBUG_TRACE_FULL 0
#define CFG_DEBUG_TRACE_LIGHT 0

#define CFG_TLBLE_EVT_QUEUE_LENGTH 5
#define CFG_TLBLE_MOST_EVENT_PAYLOAD_SIZE 255
#define TL_BLE_EVENT_FRAME_SIZE (TL_EVT_HDR_SIZE + CFG_TLBLE_MOST_EVENT_PAYLOAD_SIZE)

#define CFG_BLE_NUM_LINK 8
#define CFG_BLE_NUM_GATT_SERVICES 8
#define CFG_BLE_NUM_GATT_ATTRIBUTES 68
#define CFG_BLE_MAX_ATT_MTU 156
#define CFG_BLE_ATT_VALUE_ARRAY_SIZE 1344
#define CFG_BLE_PREPARE_WRITE_LIST_SIZE 0x3A
#define CFG_BLE_MBLOCK_COUNT 0x79
#define CFG_BLE_DATA_LENGTH_EXTENSION 1
#define CFG_BLE_PERIPHERAL_SCA 500
#define CFG_BLE_CENTRAL_SCA 0
/* The stack is told that it runs on the module, whose 32 kHz crystal is at 32774 Hz, as ST's
 * example for the module's board has it; no calibration, the LSE (ES0525 Rev 3, 2.1.1). */
#define CFG_BLE_LS_SOURCE SHCI_C2_BLE_INIT_CFG_BLE_LS_MOD5MM_DEV
#define CFG_BLE_HSE_STARTUP_TIME 0x148
#define CFG_BLE_MAX_CONN_EVENT_LENGTH 0xFFFFFFFFu
#define CFG_BLE_VITERBI_MODE 1
#define CFG_BLE_OPTIONS SHCI_C2_BLE_INIT_OPTIONS_LL_HOST
#define CFG_BLE_MAX_COC_INITIATOR_NBR 32
#define CFG_BLE_MIN_TX_POWER 0
#define CFG_BLE_MAX_TX_POWER 0
#define CFG_TX_POWER 0x18  /* 0 dBm */

#endif
