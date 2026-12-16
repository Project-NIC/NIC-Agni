/* ST's Zigbee core includes the HAL for one type; NIC-Agni has no HAL: the type as
 * stm32wbxx_hal_def.h v1.14.8 gives it. */
#ifndef STM32WBXX_HAL_DEF_H
#define STM32WBXX_HAL_DEF_H

#include "stm32wbxx.h"

typedef enum {
    HAL_OK = 0x00, HAL_ERROR = 0x01, HAL_BUSY = 0x02, HAL_TIMEOUT = 0x03
} HAL_StatusTypeDef;

#endif
