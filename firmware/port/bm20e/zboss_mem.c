/* ZBOSS's memory, as the Zigbee add-on's light switch sizes it for an end device
 * (include/zb_mem_config_custom.h there), in a file of its own built without LTO, as there
 * (src/zboss_mem_globals.c): the prebuilt stack's defaults are weak and plain, and these strong
 * definitions must be plain too (CMakeLists.txt). */
#include <zboss_api.h>

#define ZB_CONFIG_ROLE_ZED
#define ZB_CONFIG_OVERALL_NETWORK_SIZE 16
#define ZB_CONFIG_LIGHT_TRAFFIC
#define ZB_CONFIG_APPLICATION_SIMPLE
#include "zb_mem_config_common.h"
#undef ZB_CONFIG_SCHEDULER_Q_SIZE
#define ZB_CONFIG_SCHEDULER_Q_SIZE 24
#undef ZB_CONFIG_APS_DUPS_TABLE_SIZE
#define ZB_CONFIG_APS_DUPS_TABLE_SIZE 64
#include "zb_mem_config_context.h"
