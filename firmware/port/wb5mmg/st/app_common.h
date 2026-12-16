/* What ST's STM32_WPAN and its IPCC driver take from the program's common header, for NIC-Agni:
 * the macros of ST's BLE_Zigbee_Dyn_SED (v1.25.0) that they use, on ST's LL drivers. */
#ifndef APP_COMMON_H
#define APP_COMMON_H

#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "app_conf.h"
#include "stm32wbxx_ll_bus.h"
#include "stm32wbxx_ll_exti.h"
#include "stm32wbxx_ll_ipcc.h"
#include "stm32wbxx_ll_pwr.h"

#define BACKUP_PRIMASK() uint32_t primask_bit = __get_PRIMASK()
#define DISABLE_IRQ() __disable_irq()
#define RESTORE_PRIMASK() __set_PRIMASK(primask_bit)
#ifndef MAX
#define MAX(x, y) (((x) > (y)) ? (x) : (y))
#endif
#ifndef MIN
#define MIN(x, y) (((x) < (y)) ? (x) : (y))
#endif
#define DIVC(x, y) (((x) + (y) - 1) / (y))
#define PLACE_IN_SECTION(__x__) __attribute__((section(__x__)))
#define ALIGN(n) __attribute__((aligned(n)))
#define HAL_NVIC_EnableIRQ(irq) NVIC_EnableIRQ(irq)

#endif
