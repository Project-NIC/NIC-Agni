/* ST's critical section of its utilities, for NIC-Agni: the interrupts held off and restored. */
#ifndef UTILITIES_CONF_H
#define UTILITIES_CONF_H

#include "app_common.h"

#define UTILS_ENTER_CRITICAL_SECTION() \
    uint32_t primask_bit = __get_PRIMASK(); \
    __disable_irq()
#define UTILS_EXIT_CRITICAL_SECTION() __set_PRIMASK(primask_bit)

#endif
