#!/bin/sh
# ST's radio middleware for the WBA5MMG's image into the folder named:
#   tools/st_wba.sh <folder>; make image-wba ST=<headers> WBA=<folder>
# STM32_WPAN of STM32CubeWBA v1.11.0 with the libraries of ST's BLE_HeartRate_Zigbee (Bluetooth
# with Zigbee on one radio), the Zigbee stack of an end device; ST's modules, utilities and the
# example's radio glue from STM32CubeWBA v1.11.0; ST's HAL v1.11.0. Fetched, never kept in the
# repository.
set -e
to=${1:?a folder}
mkdir -p "$to"
cd "$to"
git clone -q --filter=blob:none --no-checkout \
    https://github.com/STMicroelectronics/stm32-mw-wpan wpan
git -C wpan sparse-checkout set --no-cone '/*.h' 'ble/stack/include/' \
    'ble/stack/lib/stm32wba_ble_stack_full.a' 'link_layer/ll_cmd_lib/inc/' \
    'link_layer/ll_cmd_lib/config/concurrent/ble_basic_15_4/' \
    'link_layer/ll_cmd_lib/802_15_4_ll_porting/mac_radio_port.c' 'link_layer/ll_sys/' \
    'link_layer/ll_cmd_lib/lib/LinkLayer_BLE_Basic_802_15_4_V3_0.a' \
    'link_layer/ll_cmd_lib/lib/Mac15_4_Concurrent_BLE_Basic.a' 'mac_802_15_4/core/inc/' \
    'mac_802_15_4/lib/wba_mac_lib.a' 'zigbee/include/' 'zigbee/stack/port/' \
    'zigbee/stack/ZigBeeProR23_RFD.a' 'zigbee/clusters/ZigBeeClusters.a'
git -C wpan checkout -q fbcadc7651628c0999afac2defc420eb270774a1
git clone -q --filter=blob:none --no-checkout --depth 1 --branch v1.11.0 \
    https://github.com/STMicroelectronics/STM32CubeWBA cube
git -C cube sparse-checkout set --no-cone 'Projects/Common/WPAN/Modules/' \
    'Projects/Common/WPAN/Interfaces/' 'Utilities/sequencer/' 'Utilities/tim_serv/' \
    'Utilities/lpm/tiny_lpm/' 'Utilities/misc/' \
    'Projects/NUCLEO-WBA65RI/Applications/BLE_Zigbee/BLE_HeartRate_Zigbee/STM32_WPAN/Target/' \
    'Projects/B-WBA5M-WPAN/Applications/BLE/BLE_HR_P2PServer/STM32CubeIDE/Application/User/Startup/'
git -C cube checkout -q
hal=https://raw.githubusercontent.com/STMicroelectronics/stm32wbaxx-hal-driver/v1.11.0
mkdir -p hal/Inc hal/Src
for f in hal hal_cortex hal_rcc hal_rcc_ex hal_pwr hal_pwr_ex hal_ramcfg ll_tim; do
    curl -sSfo hal/Src/stm32wbaxx_$f.c "$hal/Src/stm32wbaxx_$f.c"; done
git clone -q --filter=blob:none --no-checkout --depth 1 --branch v1.11.0 \
    https://github.com/STMicroelectronics/stm32wbaxx-hal-driver hal/git
git -C hal/git sparse-checkout set --no-cone '/Inc/'
git -C hal/git checkout -q
mv hal/git/Inc/* hal/Inc/
rm -rf hal/git
