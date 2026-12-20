# MCUboot with NIC-SDK's VBUS gate (sysbuild/mcuboot.conf): its module added to MCUboot's build, and
# NIC-SDK's patch for MCUboot applied to the SDK by west before the build (BM20E.md, The port);
# NIC-SDK beside NIC-Agni unless NIC_SDK names it.
if(NOT NIC_SDK)
  set(NIC_SDK ${CMAKE_CURRENT_LIST_DIR}/../../../../NIC-SDK)
endif()
set(mcuboot_EXTRA_ZEPHYR_MODULES ${NIC_SDK}/nrf/vbusgate CACHE INTERNAL "")
