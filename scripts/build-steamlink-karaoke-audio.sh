#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 1 || ! -f "$1/configure" || ! -f "$1/include/portaudio.h" ]]; then
    echo "Usage: bash scripts/build-steamlink-karaoke-audio.sh PORTAUDIO_SOURCE" >&2
    exit 2
fi

source_dir=$(cd "$1" && pwd)
project=$(cd "$(dirname "$0")/.." && pwd)
sdk=${STEAMLINK_SDK_PATH:-/opt/steamlink-sdk}
rootfs=${MARVELL_ROOTFS:-$sdk/rootfs}
output="$project/build/steamlink-karaoke-audio"
cross=armv7a-cros-linux-gnueabi
export PATH="$sdk/toolchain/bin:$PATH"
export LD_LIBRARY_PATH="$sdk/toolchain/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export CC="$cross-gcc --sysroot=$rootfs"
export LDFLAGS="-Wl,-rpath-link,$rootfs/lib -Wl,-rpath-link,$rootfs/usr/lib"

mkdir -p "$output/obj"
cd "$output/obj"
"$source_dir/configure" --host="$cross" --prefix="$output/install" \
    --with-alsa --without-jack --without-oss --enable-shared --enable-static
make -j"${JOBS:-4}" install
