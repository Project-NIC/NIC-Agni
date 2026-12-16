/* What ST's STM32_WPAN for the WBA takes from the program's app_common.h (STM32CubeWBA v1.11.0). */
#ifndef APP_COMMON_H
#define APP_COMMON_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "app_conf.h"
#include "hw.h"
#include "ll_sys.h"
#include "wpan_utils.h"

#define BACKUP_PRIMASK() uint32_t primask_bit = __get_PRIMASK()
#define DISABLE_IRQ() __disable_irq()
#define RESTORE_PRIMASK() __set_PRIMASK(primask_bit)
#ifndef MAX
#define MAX(x, y) (((x) > (y)) ? (x) : (y))
#endif
#ifndef MIN
#define MIN(x, y) (((x) < (y)) ? (x) : (y))
#endif
#define M_BEGIN do {
#define M_END } while (0)
#define DIVC(x, y) (((x) + (y)-1) / (y))
#define PLACE_IN_SECTION(x) __attribute__((section(x)))

#endif
