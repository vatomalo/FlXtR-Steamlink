#!/usr/bin/env bash
# Builds the GPU spike core: x86 (default, for a compile check) or arm (Steam Link SDK).
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build/gpu-spike
if [ "${1:-}" = arm ]; then
  sdk=${STEAMLINK_SDK_PATH:-/opt/dockers/storage/toolchains/steamlink-sdk}
  set +u; source "$sdk/setenv.sh"; set -u
  $CC -O2 -std=gnu99 -Wall -Wextra -fPIC -shared tools/som_gpu_spike/som_gpu_spike.c \
    -o build/gpu-spike/som_gpu_spike_libretro.so -lGLESv2
  "$STRIP" build/gpu-spike/som_gpu_spike_libretro.so
else
  cc -O2 -std=gnu99 -Wall -Wextra -fPIC -shared tools/som_gpu_spike/som_gpu_spike.c \
    -o build/gpu-spike/som_gpu_spike_libretro.so -lGLESv2
fi
file build/gpu-spike/som_gpu_spike_libretro.so
