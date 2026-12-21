# The BM20E's two programs: the core, this port and the phone's window, with Zigbee's radio or,
# built with FILE_SUFFIX=matter, Thread's with Matter; on the nRF Connect SDK v3.4.2 with the
# Zigbee R23 add-on v2.0.0, for the nRF54LM20 DK's board files, with this folder's overlays and
# configurations, agni.conf added to each program's own (BM20E.md, The port and The radio):
#   west build -b nrf54lm20dk/nrf54lm20a/cpuapp port/bm20e [-- -DFILE_SUFFIX=matter]
cmake_minimum_required(VERSION 3.20.0)
list(APPEND EXTRA_CONF_FILE ${CMAKE_CURRENT_SOURCE_DIR}/agni.conf)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(agni)

# The core, with NIC-SDK's boot log from NIC-SDK beside NIC-Agni unless NIC_SDK names it.
if(NOT NIC_SDK)
  set(NIC_SDK ${CMAKE_CURRENT_SOURCE_DIR}/../../../../NIC-SDK)
endif()
file(GLOB CORE ${CMAKE_CURRENT_SOURCE_DIR}/../../core/*.c)
target_sources(app PRIVATE port.c window.c usb.c ${CORE} ${NIC_SDK}/bootlog/bootlog.c)
target_include_directories(app PRIVATE ${NIC_SDK}/bootlog)

if(CONFIG_CHIP)
  # Thread's program, as Nordic's Matter samples are built (samples/matter/thermostat), Nordic's
  # common code without the DK's board, whose buttons and LEDs the unit has not; the data model
  # agni.zap, its agni.matter and zap-generated/ made from it by the Matter SDK's ZAP script
  # (BM20E.md, The radio).
  include(${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/config/nrfconnect/app/enable-gnu-std.cmake)
  include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/source_common.cmake)
  include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/data_model.cmake)
  include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/zap_helpers.cmake)
  get_target_property(sources app SOURCES)
  list(FILTER sources EXCLUDE REGEX "/samples/matter/common/src/board/")
  set_property(TARGET app PROPERTY SOURCES ${sources})
  ncs_get_zap_parent_dir(ZAP_PARENT_DIR)
  target_include_directories(app PRIVATE ${ZAP_PARENT_DIR})
  target_sources(app PRIVATE radio_matter.cpp)
  ncs_configure_data_model()
else()
  # Zigbee's program, ZBOSS's memory sized as the add-on's light switch sizes it, without LTO.
  target_sources(app PRIVATE radio.c zboss_mem.c)
  if(CONFIG_LTO)
    set_source_files_properties(zboss_mem.c PROPERTIES COMPILE_OPTIONS -fno-lto)
  endif()
endif()
