/* ST's HAL for the WBA (v1.11.0) as ST's radio glue uses it: the clocks, the power, the cortex,
 * the flash and the RAM's wait states; the HAL's time is the port's milliseconds (HAL_GetTick in
 * radio.c). */
#ifndef STM32WBAXX_HAL_CONF_H
#define STM32WBAXX_HAL_CONF_H

#define HAL_MODULE_ENABLED
#define HAL_CORTEX_MODULE_ENABLED
#define HAL_FLASH_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_PWR_MODULE_ENABLED
#define HAL_RAMCFG_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_RNG_MODULE_ENABLED

#define HSE_VALUE 32000000UL
#define HSE_STARTUP_TIMEOUT 100UL
#define HSI_VALUE 16000000UL
#define LSI_VALUE 32000UL
#define LSE_VALUE 32768UL
#define LSE_STARTUP_TIMEOUT 5000UL
#define VDD_VALUE 3300UL
#define TICK_INT_PRIORITY ((1UL << __NVIC_PRIO_BITS) - 1UL)
#define USE_RTOS 0U
#define PREFETCH_ENABLE 0U
#define USE_HAL_ADC_REGISTER_CALLBACKS 0U

#include "stm32wbaxx_hal_rcc.h"
#include "stm32wbaxx_hal_gpio.h"
#include "stm32wbaxx_hal_cortex.h"
#include "stm32wbaxx_hal_flash.h"
#include "stm32wbaxx_hal_pwr.h"
#include "stm32wbaxx_hal_ramcfg.h"
#include "stm32wbaxx_hal_rng.h"

#define assert_param(expr) ((void)0U)

#endif
