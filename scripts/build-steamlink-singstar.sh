#!/usr/bin/env bash
set -eo pipefail
cd "$(dirname "$0")/.."
sdk=${STEAMLINK_SDK_PATH:-/opt/steamlink-sdk}
rootfs=${MARVELL_ROOTFS:-$sdk/rootfs}
export LD_LIBRARY_PATH="$sdk/toolchain/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
cc="$sdk/toolchain/bin/armv7a-cros-linux-gnueabi-gcc"
mkdir -p build
"$cc" --sysroot="$rootfs" -Wl,-rpath-link,"$rootfs/lib" -std=c99 -Os -Wall -Wextra -Werror tools/steamlink_singstar_probe.c \
    -o build/steamlink-singstar-probe -lasound
