/* What ST's utilities ask of the program (STM32CubeWBA v1.11.0): their critical sections as the
 * interrupts masked, as ST's examples set them. */
#ifndef UTILITIES_CONF_H
#define UTILITIES_CONF_H

#include <string.h>
#include "cmsis_compiler.h"

#define UTIL_PLACE_IN_SECTION(x) __attribute__((section(x)))
#undef ALIGN
#define ALIGN(n) __attribute__((aligned(n)))

#define UTILS_INIT_CRITICAL_SECTION()
#define UTILS_ENTER_CRITICAL_SECTION() \
    uint32_t primask_bit = __get_PRIMASK(); \
    __disable_irq()
#define UTILS_EXIT_CRITICAL_SECTION() __set_PRIMASK(primask_bit)
#define UTILS_ENTER_LIMITED_CRITICAL_SECTION(x) \
    uint32_t basepri_value = __get_BASEPRI(); \
    __set_BASEPRI_MAX(x)
#define UTILS_EXIT_LIMITED_CRITICAL_SECTION() __set_BASEPRI(basepri_value)

#define UTIL_SEQ_INIT_CRITICAL_SECTION() UTILS_INIT_CRITICAL_SECTION()
#define UTIL_SEQ_ENTER_CRITICAL_SECTION() UTILS_ENTER_CRITICAL_SECTION()
#define UTIL_SEQ_EXIT_CRITICAL_SECTION() UTILS_EXIT_CRITICAL_SECTION()
#define UTIL_SEQ_MEMSET8(dest, value, size) memset((dest), (value), (size))

#define UTIL_LPM_DRIVER_MAX_NUM 10
#define UTIL_LPM_LEGACY_ENABLED 0

#endif
