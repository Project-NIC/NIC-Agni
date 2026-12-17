# NIC-Agni's firmware on a computer: the core with the simulated port, its test, the layout's
# check against FRAMES.md, and the modules' ports held to port.h; the WB5MMG's and the WBA5MMG's to
# ST's headers, where ST=<folder> names them (tools/st_headers.sh). No maker's SDK is needed. The
# WB5MMG's image by arm-none-eabi-gcc, with ST's radio middleware in WPAN=<folder>
# (tools/st_wpan.sh); the WBA5MMG's with ST's in WBA=<folder> (tools/st_wba.sh). The BM20E's is
# Zephyr's, built by west on the nRF Connect SDK with Nordic's Zigbee add-on and the compiler in
# NCS=<folder> (tools/ncs.sh, port/bm20e/CMakeLists.txt).

CC ?= cc
CFLAGS ?= -std=c99 -Wall -Wextra -Werror -O2
FRAMES ?= ../FRAMES.md
ST ?=
WPAN ?=
WBA ?=
CORE = $(wildcard core/*.c)

.PHONY: test test-page ports wb5mmg wba5mmg image image-wba image-bm20e image-bm20e-matter clean

test: build/test_core ports
	./build/test_core
	python3 tests/check_layout.py $(FRAMES)

build/test_core: $(CORE) port/host/port_host.c tests/test_core.c core/*.h port/*.h port/host/*.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(CORE) port/host/port_host.c tests/test_core.c

# The simulated unit that the page's tests speak to, and those tests (../page/test), which want
# Node 20 or newer.
build/unit_host: $(CORE) port/host/port_host.c tests/unit_host.c core/*.h port/*.h port/host/*.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(CORE) port/host/port_host.c tests/unit_host.c

test-page: build/unit_host
	node --test ../page/test/frames.test.mjs

ports:
	if [ -n "$(ST)" ]; then $(MAKE) wb5mmg wba5mmg; fi

# The WB5MMG's port for its Cortex-M4, by clang, against the headers in ST; its radio with ST's
# middleware by `make image`.
wb5mmg:
	clang --target=thumbv7em-none-eabihf -mcpu=cortex-m4 -mfloat-abi=hard $(CFLAGS) -fsyntax-only \
		-DSTM32WB55xx -DCORE_CM4 -isystem $(ST) port/wb5mmg/port.c

# The WBA5MMG's port for its Cortex-M33, by clang, against the headers in ST; its radio with ST's
# middleware by `make image-wba`.
wba5mmg:
	clang --target=thumbv8m.main-none-eabihf -mcpu=cortex-m33 -mfloat-abi=hard $(CFLAGS) \
		-fsyntax-only -DSTM32WBA5Mxx -isystem $(ST) port/wba5mmg/port.c

# The WB5MMG's image: the core, the port and ST's middleware for its radio, linked where ST's
# BLE_Ota starts it; the sizes reported. __weak as ST's HAL defines it, which the middleware takes
# for granted.
ARM = arm-none-eabi-
MCU = -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
TLP = $(WPAN)/interface/patterns/ble_thread
WPAN_C = $(addprefix $(TLP)/tl/,tl_mbox.c shci_tl.c shci_tl_if.c hci_tl.c hci_tl_if.c \
	tl_zigbee_hci.c) $(TLP)/shci/shci.c \
	$(addprefix $(WPAN)/ble/core/auto/,ble_gap_aci.c ble_gatt_aci.c ble_hal_aci.c ble_hci_le.c) \
	$(WPAN)/ble/core/template/osal.c $(WPAN)/utilities/otp.c $(WPAN)/utilities/stm_list.c \
	$(WPAN)/zigbee/core/src/zigbee_core_wb.c $(WPAN)/hw_ipcc.c
WPAN_I = $(WPAN) $(WPAN)/ble $(WPAN)/ble/core $(WPAN)/ble/core/auto \
	$(WPAN)/ble/core/template $(TLP) $(TLP)/tl $(TLP)/shci $(WPAN)/utilities \
	$(WPAN)/zigbee/core/inc $(WPAN)/zigbee/stack $(WPAN)/zigbee/stack/include \
	$(WPAN)/zigbee/stack/include/mac
IMG_F = $(MCU) -Os -g -ffunction-sections -fdata-sections -DSTM32WB55xx -DCORE_CM4 -DZIGBEE_WB \
	-Iport/wb5mmg/st $(addprefix -isystem ,$(WPAN_I)) -isystem $(ST) '-D__weak=__attribute__((weak))'

image: build/agni.elf
	$(ARM)size build/agni.elf

build/agni.elf: $(CORE) core/*.h port/*.h port/wb5mmg/*.c port/wb5mmg/*.h port/wb5mmg/st/*.h \
		port/wb5mmg/agni.ld
	mkdir -p build/wpan
	for f in $(WPAN_C); do \
		$(ARM)gcc $(IMG_F) -w -c $$f -o build/wpan/`basename $$f .c`.o || exit 1; done
	$(ARM)gcc $(IMG_F) -std=c99 -Wall -Wextra -Werror -o $@ $(CORE) port/wb5mmg/*.c \
		$(WPAN)/startup_stm32wb55rgvx.s build/wpan/*.o $(WPAN)/zigbee/lib/stm32wb_zigbee_wb_lib.a \
		-T port/wb5mmg/agni.ld --specs=nano.specs -Wl,--gc-sections,-Map=build/agni.map

# The WBA5MMG's image: the core, the port and ST's STM32_WPAN for its radio, ST's sources compiled
# as they are, with the libraries and the defines of ST's BLE_HeartRate_Zigbee, Zigbee's those of
# an end device; the sizes reported.
MCU33 = -mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard
WC = $(WBA)/cube/Projects/Common/WPAN
WU = $(WBA)/cube/Utilities
WX = $(WBA)/cube/Projects
WT = $(WX)/NUCLEO-WBA65RI/Applications/BLE_Zigbee/BLE_HeartRate_Zigbee/STM32_WPAN/Target
WP = $(WBA)/wpan
WLL = $(WP)/link_layer/ll_cmd_lib
WBA_C = $(WC)/Modules/scm.c $(wildcard $(WC)/Modules/BasicAES/*.c) \
	$(addprefix $(WC)/Interfaces/,hw_rng.c hw_aes.c) $(WU)/sequencer/stm32_seq.c \
	$(addprefix $(WT)/,linklayer_plat.c ll_sys_if.c power_table.c mac_sys_if.c) \
	$(addprefix $(WP)/link_layer/ll_sys/src/ll_sys_,cs.c dp_slp.c intf.c startup.c) \
	$(WLL)/802_15_4_ll_porting/mac_radio_port.c \
	$(addprefix $(WBA)/hal/Src/stm32wbaxx_,hal.c hal_cortex.c hal_rcc.c hal_rcc_ex.c hal_pwr.c \
	hal_pwr_ex.c hal_ramcfg.c ll_tim.c)
WBA_I = $(WBA)/hal/Inc $(WP) $(WP)/ble/stack/include $(WP)/ble/stack/include/auto $(WLL)/inc \
	$(WLL)/inc/_40nm_reg_files $(WLL)/inc/ot_inc $(WLL)/config/concurrent/ble_basic_15_4 \
	$(WP)/link_layer/ll_sys/inc $(WP)/mac_802_15_4/core/inc $(WP)/zigbee/include \
	$(WP)/zigbee/stack/port $(WP)/zigbee/stack/port/mac $(WP)/zigbee/stack/port/stm32wba \
	$(WC)/Modules $(WC)/Modules/BasicAES $(WC)/Modules/RTDebug $(WC)/Interfaces $(WU)/sequencer \
	$(WU)/lpm/tiny_lpm $(WU)/misc $(WT)
WBA_L = $(WP)/ble/stack/lib/stm32wba_ble_stack_full.a \
	$(WLL)/lib/LinkLayer_BLE_Basic_802_15_4_V3_0.a $(WLL)/lib/Mac15_4_Concurrent_BLE_Basic.a \
	$(WP)/mac_802_15_4/lib/wba_mac_lib.a $(WP)/zigbee/stack/ZigBeeProR23_RFD.a \
	$(WP)/zigbee/clusters/ZigBeeClusters.a
WS = $(WX)/B-WBA5M-WPAN/Applications/BLE/BLE_HR_P2PServer/STM32CubeIDE/Application/User
WBA_S = $(WS)/Startup/startup_stm32wba5mjghx.s
WBA_F = $(MCU33) -Os -g -ffunction-sections -fdata-sections -DSTM32WBA5Mxx -DUSE_FULL_LL_DRIVER \
	-DUSE_HAL_DRIVER -DBLE_LL -DBLE_STACK_BASIC_FEATURES -DMAC -DMAC_LAYER -DCONFIG_ZB_REV=23 \
	-Iport/wba5mmg/st $(addprefix -isystem ,$(WBA_I)) -isystem $(ST) \
	'-D__weak=__attribute__((weak))'

image-wba: build/agni-wba.elf
	$(ARM)size build/agni-wba.elf

build/agni-wba.elf: $(CORE) core/*.h port/*.h port/wba5mmg/*.c port/wba5mmg/*.h \
		port/wba5mmg/st/*.h port/wba5mmg/agni.ld
	mkdir -p build/wba
	for f in $(WBA_C); do \
		$(ARM)gcc $(WBA_F) -w -c $$f -o build/wba/`basename $$f .c`.o || exit 1; done
	$(ARM)gcc $(WBA_F) -std=c99 -Wall -Wextra -Werror -o $@ $(CORE) port/wba5mmg/*.c \
		$(WBA_S) build/wba/*.o \
		-Wl,--start-group $(WBA_L) -Wl,--end-group -T port/wba5mmg/agni.ld \
		--specs=nano.specs -Wl,--gc-sections,-Map=build/agni-wba.map

# The BM20E's two programs by west, with MCUboot, the SDK, GN and the compiler in NCS
# (tools/ncs.sh): Zigbee's, and Thread's with Matter; each reports its sizes. Zigbee's under the
# names of Zephyr's gnuarmemb setting, which ZBOSS's library wants; Thread's under the compiler's
# own, as Zephyr's cross-compile setting finds its picolibc, on which the compiler carries C++'s
# full library that Matter wants: it has no newlib.
BM20E_WEST = cd $(abspath $(NCS))/ws && PATH=$(abspath $(NCS))/gn:$$PATH $(BM20E_GCC) \
	west build -b nrf54lm20dk/nrf54lm20a/cpuapp -s $(CURDIR)/port/bm20e

image-bm20e: BM20E_GCC = ZEPHYR_TOOLCHAIN_VARIANT=gnuarmemb \
	GNUARMEMB_TOOLCHAIN_PATH=$(abspath $(NCS))/gcc
image-bm20e:
	$(BM20E_WEST) -d $(CURDIR)/build/bm20e

image-bm20e-matter: BM20E_GCC = ZEPHYR_TOOLCHAIN_VARIANT=cross-compile \
	CROSS_COMPILE_TOOLCHAIN_PATH=$(abspath $(NCS))/arm-zephyr-eabi \
	CROSS_COMPILE=$(abspath $(NCS))/arm-zephyr-eabi/bin/arm-zephyr-eabi-
image-bm20e-matter:
	$(BM20E_WEST) -d $(CURDIR)/build/bm20e-matter -- -DFILE_SUFFIX=matter

clean:
	rm -rf build
