/* What ST's STM32_WPAN for the WBA takes from the program's main.h (STM32CubeWBA v1.11.0). */
#ifndef MAIN_H
#define MAIN_H

#include "stm32wbaxx_hal.h"
#include "app_conf.h"
#include "app_common.h"
#include "stm32wbaxx_ll_bus.h"
#include "stm32wbaxx_ll_cortex.h"
#include "stm32wbaxx_ll_pwr.h"
#include "stm32wbaxx_ll_rcc.h"
#include "stm32wbaxx_ll_system.h"
#include "stm32wbaxx_ll_tim.h"

void Error_Handler(void);

#endif
