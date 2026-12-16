/* What ST's system clock manager asks (STM32CubeWBA v1.11.0, ST's common_wpan_conf.h): its
 * users. */
#ifndef COMMON_WPAN_CONF_H
#define COMMON_WPAN_CONF_H

#define CFG_USE_SEQUENCER 1
typedef enum { SCM_USER_APP, SCM_USER_LL_FW, SCM_USER_LL_HW_RCO_CLBR, SCM_USER_MAX } scm_user_id_t;
#define SCM_DBG_PRINTF(...)

#endif
