#!/bin/sh
# ST's and Arm's headers that the WB5MMG's and the WBA5MMG's ports are held to, some 6 MB, into the
# folder named:
#   tools/st_headers.sh <folder>; make wb5mmg wba5mmg ST=<folder>
# Single files at fixed releases, no maker's SDK.
set -e
to=${1:?a folder}
mkdir -p "$to"
cd "$to"
hal=https://raw.githubusercontent.com/STMicroelectronics/stm32wbxx-hal-driver/v1.14.8/Inc
dev=https://raw.githubusercontent.com/STMicroelectronics/cmsis-device-wb/v1.12.4/Include
arm=https://raw.githubusercontent.com/ARM-software/CMSIS_5/5.9.0/CMSIS/Core/Include
for f in adc bus cortex exti gpio hsem i2c ipcc iwdg lptim pwr rcc rng rtc spi system tim utils; do
    curl -sSfO "$hal/stm32wbxx_ll_$f.h"
done
for f in stm32wb55xx.h stm32wbxx.h system_stm32wbxx.h; do curl -sSfO "$dev/$f"; done
for f in core_cm4.h cmsis_version.h cmsis_compiler.h cmsis_gcc.h mpu_armv7.h; do
    curl -sSfO "$arm/$f"
done
wba=https://raw.githubusercontent.com/STMicroelectronics/stm32wbaxx-hal-driver/v1.11.0/Inc
dva=https://raw.githubusercontent.com/STMicroelectronics/cmsis-device-wba/v1.11.0/Include
for f in adc bus cortex exti gpio i2c iwdg lptim pwr rcc rng rtc spi system tim; do
    curl -sSfO "$wba/stm32wbaxx_ll_$f.h"
done
for f in stm32wba5mxx.h stm32wbaxx.h system_stm32wbaxx.h; do curl -sSfO "$dva/$f"; done
for f in core_cm33.h mpu_armv8.h; do curl -sSfO "$arm/$f"; done
