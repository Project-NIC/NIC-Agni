/* The sequencer's priorities that ST's radio glue names (STM32CubeWBA v1.11.0), as ST's
 * BLE_HeartRate_Zigbee sets them. */
#ifndef STM32_RTOS_H
#define STM32_RTOS_H

#include "stm32_seq.h"

#define TASK_PRIO_RNG CFG_SEQ_PRIO_0
#define TASK_PRIO_LINK_LAYER CFG_SEQ_PRIO_0
#define TASK_PRIO_MAC_LAYER CFG_SEQ_PRIO_1
#define TASK_PRIO_ZIGBEE_LAYER CFG_SEQ_PRIO_1

#endif
