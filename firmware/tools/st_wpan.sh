#!/bin/sh
# ST's radio middleware for the WB5MMG's image, some 8 MB, into the folder named:
#   tools/st_wpan.sh <folder>; make image ST=<headers> WPAN=<folder>
# STM32_WPAN as released with the radio's binaries V1.25.0, ST's IPCC driver from its example
# BLE_Zigbee_Dyn_SED and its startup; fetched, never kept in the repository.
set -e
to=${1:?a folder}
git clone -q --filter=blob:none --no-checkout \
    https://github.com/STMicroelectronics/stm32-mw-wpan "$to"
cd "$to"
git sparse-checkout set --no-cone '/*.h' 'ble/*.h' 'ble/core/' 'interface/patterns/ble_thread/' \
    'utilities/' 'zigbee/core/' 'zigbee/platform/' 'zigbee/stack/' \
    'zigbee/lib/stm32wb_zigbee_wb_lib.a'
git checkout -q 1bd646cc51ef0be3b0cea4ce536811655c1def19
ex=https://raw.githubusercontent.com/STMicroelectronics/STM32CubeWB/v1.25.0/Projects
ex=$ex/P-NUCLEO-WB55.Nucleo/Applications/BLE_Zigbee/BLE_Zigbee_Dyn_SED
curl -sSfO "$ex/STM32_WPAN/Target/hw_ipcc.c"
curl -sSfO "$ex/STM32CubeIDE/Application/User/Core/Startup/startup_stm32wb55rgvx.s"
