/* The configuration that ST's STM32_WPAN for the WBA (STM32CubeWBA v1.11.0) asks of the program,
 * for NIC-Agni: the values of ST's example BLE_HeartRate_Zigbee, Bluetooth and Zigbee on the one
 * radio, with one Bluetooth link; no log, no debug pins, no calibration by the temperature; the
 * system clock managed on TIM17, the piezo's TIM16 left to the port. */
#ifndef APP_CONF_H
#define APP_CONF_H

#include "stm32wbaxx.h"
#include "utilities_conf.h"

/* Bluetooth: one link, ST's sizes otherwise; the unit's one service of two characteristics */
#define CFG_TX_POWER 0x19u  /* −0.3 dBm, ST's */
#define CFG_BLE_OPTIONS 0u
#define CFG_PRIVACY PRIVACY_DISABLED
#define CFG_BLE_NUM_LINK 1u
#define CFG_BLE_NUM_STATE_MACHINES 2u  /* the advertising and the link */
#define CFG_BLE_ATT_MTU_MAX 23u         /* the frames' 20 bytes (FRAME_MAX) */
#define CFG_BLE_EATT_BEARER_PER_LINK 0u
#define CFG_BLE_ATTR_PREPARE_WRITE_VALUE_SIZE 30u
#define CFG_BLE_MBLOCK_COUNT_MARGIN 0x15u
#define CFG_BLE_COC_NBR_MAX 64u
#define CFG_BLE_COC_MPS_MAX 23u
#define CFG_BLE_COC_INITIATOR_NBR_MAX 32u
#define CFG_BLE_MBLOCK_COUNT                                                              \
    (BLE_MBLOCKS_CALC(BLE_DEFAULT_PREP_WRITE_LIST_SIZE,                                  \
                      MAX(MAX(CFG_BLE_ATT_MTU_MAX, CFG_BLE_COC_MPS_MAX), SM_MTU),        \
                      CFG_BLE_NUM_LINK) + CFG_BLE_MBLOCK_COUNT_MARGIN)
#define CFG_BLE_HOST_EVENT_BUF_SIZE 512u
#define CFG_BLE_NUM_GATT_SERVICES (BLE_DEFAULT_NUM_GATT_SERVICES + 1u)
#define CFG_BLE_NUM_GATT_ATTRIBUTES (BLE_DEFAULT_NUM_GATT_ATTRIBUTES(CFG_BLE_OPTIONS, 0) + 5u)
#define CFG_BLE_ATT_VALUE_ARRAY_SIZE \
    (BLE_DEFAULT_ATT_VALUE_ARRAY_SIZE(CFG_BLE_OPTIONS, CFG_BLE_NUM_LINK, 4) + 100u)
#define CFG_BLE_NVM_U64 16u  /* no pairing kept */

/* the low-power manager: the link layer's limits read before Stop 1 */
#define CFG_LPM_LEVEL 1u
#define CFG_LPM_STOP1_SUPPORTED 1u
#define CFG_LPM_STOP2_SUPPORTED 0u
#define CFG_LPM_STANDBY_SUPPORTED 0u
#define CFG_LPM_STDBY_SUPPORTED 0u
typedef enum {
    CFG_LPM_APP,
    CFG_LPM_LOG,
    CFG_LPM_LL_DEEPSLEEP,
    CFG_LPM_LL_HW_RCO_CLBR,
    CFG_LPM_PKA_OVR_IT,
} CFG_LPM_Id_t;

/* the sequencer's tasks and events */
typedef enum {
    CFG_TASK_HW_RNG,
    CFG_TASK_LINK_LAYER,
    CFG_TASK_BLE_HOST,
    CFG_TASK_BLE_EVENTS,
    CFG_TASK_BLE_TIMER,
    CFG_TASK_MAC_LAYER,
    CFG_TASK_ZIGBEE_LAYER,
    CFG_TASK_NBR
} CFG_Task_Id_t;
typedef enum { CFG_SEQ_PRIO_0, CFG_SEQ_PRIO_1, CFG_SEQ_PRIO_NBR } CFG_SEQ_Prio_Id_t;
#define UTIL_SEQ_CONF_TASK_NBR CFG_TASK_NBR
#define UTIL_SEQ_CONF_PRIO_NBR CFG_SEQ_PRIO_NBR
#define TASK_LINK_LAYER (1u << CFG_TASK_LINK_LAYER)
#define TASK_MAC_LAYER (1u << CFG_TASK_MAC_LAYER)
#define TASK_ZIGBEE_LAYER (1u << CFG_TASK_ZIGBEE_LAYER)
typedef enum { CFG_EVENT_LINK_LAYER, CFG_EVENT_MAC_LAYER, CFG_EVENT_ZIGBEE_LAYER } CFG_Event_Id_t;
#define EVENT_LINK_LAYER (1u << CFG_EVENT_LINK_LAYER)
#define EVENT_MAC_LAYER (1u << CFG_EVENT_MAC_LAYER)
#define EVENT_ZIGBEE_LAYER (1u << CFG_EVENT_ZIGBEE_LAYER)

/* the radio's interrupts, ST's priorities; the port's own below them (port.c) */
#define RADIO_INTR_NUM RADIO_IRQn
#define RADIO_INTR_PRIO_HIGH 0u
#define RADIO_INTR_PRIO_LOW 5u
#define RADIO_SW_LOW_INTR_NUM HASH_IRQn
#define RADIO_SW_LOW_INTR_PRIO 15u
#define RCC_INTR_PRIO 1u
#define CFG_SCM_USE_TIM17 1
#define CFG_SCM_TIMER_IRQ_PRIO 1u
#define CFG_RF_TX_POWER_TABLE_ID 0u  /* the module's, as ST's B-WBA5M-WPAN examples */
#define CFG_RADIO_LSE_SLEEP_TIMER_CUSTOM_SCA_RANGE 0u
#define USE_TEMPERATURE_BASED_RADIO_CALIBRATION 0
#define CFG_HW_RNG_POOL_SIZE 32u
#define CFG_HW_RNG_POOL_THRESHOLD 16u

#define CFG_LOG_SUPPORTED 0u
#define CFG_DEBUGGER_LEVEL 0u
#define CFG_RT_DEBUG_GPIO_MODULE 0
#define CFG_RT_DEBUG_DTB 0

#endif
