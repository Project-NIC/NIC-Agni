/* The low-power modes that ST's radio glue names (STM32CubeWBA v1.11.0): the port goes down to
 * Stop 1 at most; the limits are kept in radio.c. */
#ifndef STM32_LPM_IF_H
#define STM32_LPM_IF_H

typedef enum {
    UTIL_LPM_IDLE_MODE,
    UTIL_LPM_SLEEP_MODE,
    UTIL_LPM_STOP1_MODE,
    UTIL_LPM_NUM_MODES
} UTIL_LPM_Mode_t;
#define UTIL_LPM_MAX_MODE (UTIL_LPM_NUM_MODES - 1)

#endif
