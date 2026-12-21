#!/bin/sh
# The BM20E's SDK and compiler into the folder named, with west, Zephyr's and the Matter SDK's
# Python packages from pip (firmware/README.md):
#   tools/ncs.sh <folder>; make image-bm20e image-bm20e-matter NCS=<folder>
# Nordic's Zigbee R23 add-on v2.0.0, whose manifest names the nRF Connect SDK v3.4.2, as a west
# workspace taken shallow and narrowed to the projects the builds need, the manifests imported in
# turn: with MCUboot, and the Matter SDK with OpenThread for Thread's program; the Zephyr SDK
# 1.0.1's GCC 14.3 for Arm, as the add-on's ZBOSS comes compiled for GCC 14's LTO alone, also under
# the names Zephyr's gnuarmemb setting looks for; GN, which builds the Matter SDK's library, the
# version its pigweed names. Some 3 GB on disk, 0.7 GB of it the Matter SDK with OpenThread and
# MCUboot. Fetched, never kept in the repository. Then NIC-SDK's patch for MCUboot, which its VBUS
# gate wants (port/bm20e/sysbuild.cmake), from NIC-SDK beside NIC-Agni unless NIC_SDK names it,
# applied by git: west's patch command wants Zephyr's Python packages, which come after this script
# from the files it fetches (nrf/patches/patches.yml names the patch and its module).
set -e
to=${1:?a folder}
nic=${NIC_SDK:-$(cd "$(dirname "$0")/../../.." && pwd)/NIC-SDK}
mkdir -p "$to"
cd "$to"
west init -m https://github.com/nrfconnect/ncs-zigbee --mr v2.0.0 ws
cd ws
west config manifest.project-filter -- '-.*,+nrf'
west update --narrow -o=--depth=1 nrf
west config manifest.project-filter -- '-.*,+nrf,+zephyr'
west update --narrow -o=--depth=1
west config manifest.project-filter -- '-.*,+nrf,+zephyr,+nrfxlib,+hal_nordic,+cmsis_6,+mbedtls,'\
'+oberon-psa-crypto,+tf-psa-crypto,+zcbor,+picolibc,+mcuboot,+matter,+openthread'
west update --narrow -o=--depth=1
git -C bootloader/mcuboot apply "$nic/nrf/patches/mcuboot-wait-for-dfu-with-vbus.patch"
cd ..
sdk=https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v1.0.1
tc=toolchain_gnu_linux-x86_64_arm-zephyr-eabi.tar.xz
curl -sSfLO "$sdk/$tc"
curl -sSfL "$sdk/sha256.sum" | grep " $tc\$" | sha256sum -c -
tar xf "$tc"
rm "$tc"
mkdir -p gcc/bin
for f in arm-zephyr-eabi/bin/arm-zephyr-eabi-*; do
    ln -sf "../../$f" "gcc/bin/arm-none-eabi-${f##*/arm-zephyr-eabi-}"
done
ln -sfn ../arm-zephyr-eabi/arm-zephyr-eabi gcc/arm-none-eabi
gn=https://chrome-infra-packages.appspot.com/dl/gn/gn/linux-amd64/+
mkdir -p gn
curl -sSfL -o gn/gn.zip "$gn/git_revision:97b68a0bb62b7528bc3491c7949d6804223c2b82"
(cd gn && unzip -q gn.zip gn && rm gn.zip)
