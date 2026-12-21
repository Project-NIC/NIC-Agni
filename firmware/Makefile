# NIC-Agni's firmware on a computer: the core with the simulated port, its test and the layout's
# check against FRAMES.md; no maker's SDK is needed, NIC-SDK's boot log alone, from NIC-SDK beside
# NIC-Agni unless NIC_SDK names it. The BM20E's two programs are Zephyr's, built by west on the nRF
# Connect SDK with Nordic's Zigbee add-on and the compiler in NCS=<folder> (tools/ncs.sh,
# port/bm20e/CMakeLists.txt).

CC ?= cc
CFLAGS ?= -std=c99 -Wall -Wextra -Werror -O2
FRAMES ?= ../FRAMES.md
NIC_SDK ?= ../../NIC-SDK
CORE = $(wildcard core/*.c) $(NIC_SDK)/bootlog/bootlog.c
CFLAGS += -I$(NIC_SDK)/bootlog

.PHONY: test test-page image-bm20e image-bm20e-matter clean

test: build/test_core
	./build/test_core
	python3 tests/check_layout.py $(FRAMES)

build/test_core: $(CORE) port/host/port_host.c tests/test_core.c core/*.h port/*.h port/host/*.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(CORE) port/host/port_host.c tests/test_core.c

# The simulated unit that the page's tests speak to, and those tests (../page/test), which want
# Node 20 or newer: the frames over Bluetooth, the cable's framing and the loader's requests, and
# the cable's port over WebUSB.
build/unit_host: $(CORE) port/host/port_host.c tests/unit_host.c core/*.h port/*.h port/host/*.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(CORE) port/host/port_host.c tests/unit_host.c

test-page: build/unit_host
	node --test ../page/test/frames.test.mjs ../page/test/cable.test.mjs \
		../page/test/usbserial.test.mjs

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
