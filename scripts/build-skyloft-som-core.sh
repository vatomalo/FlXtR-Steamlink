#!/usr/bin/env bash
# SkyLoft runner: build the standalone SOM Ultimate core for one or more
# targets inside the existing builder images (no FlXtR app build).
#
#   build-skyloft-som-core.sh TARGET[,TARGET...]|all
#
# steamlink-armv7  the pinned Valve SDK in toolchains/steamlink-sdk (on the host)
# android-armv7, android-arm64  flxtr-android-builder:skyloft (its NDK)
# linux-x86_64     flxtr-desktop-builder:skyloft (Ubuntu 22.04, glibc 2.35:
#                  also the Steam Deck build)
# windows-x86_64   SkyLoft's llvm-mingw in build-cache/windows-sdk
#
# Each target gets its own log beside the build log; artifacts land in
# dist/som-core/ of the build checkout.
set -euo pipefail
storage=${FLXTR_STORAGE:-/opt/dockers/storage}
repo=${FLXTR_BUILD_SOURCE:-$storage/projects/FlXtR/source}
cd "$repo"
all=(steamlink-armv7 android-armv7 android-arm64 linux-x86_64 windows-x86_64)
request=${1:-steamlink-armv7}
[[ $request == all ]] && request=$(IFS=,; echo "${all[*]}")
IFS=, read -r -a targets <<< "$request"
commit=$(git rev-parse HEAD)
dirty=
[[ -z "$(git status --porcelain -- src scripts/build-som-core.sh patches packaging/som-core)" ]] || dirty=-dirty
logs=$storage/build-logs
mkdir -p "$logs" dist/som-core
stamp=$(date -u +%Y%m%dT%H%M%SZ)
user=(--user "$(id -u):$(id -g)")
common=(--rm --cpus=3 --memory=4g -v "$repo:/src" -w /src -e "SOM_CORE_COMMIT=$commit" -e "SOM_CORE_DIRTY=$dirty" -e JOBS=3)
failed=()
for target in "${targets[@]}"; do
    log="$logs/som-core-$target-$stamp.log"
    echo "=== SOM Ultimate core: $target (log $log)"
    case "$target" in
        steamlink-armv7)
            sdk=$storage/toolchains/steamlink-sdk
            [[ -f "$sdk/setenv.sh" ]] || { echo 'Steam Link SDK missing: run build-skyloft-steamlink.sh once.' | tee "$log"; failed+=("$target"); continue; }
            # The SDK is a complete cross toolchain + sysroot: no image needed.
            run=(env "STEAMLINK_SDK_PATH=$sdk" "SOM_CORE_COMMIT=$commit" "SOM_CORE_DIRTY=$dirty" JOBS=3
                 bash scripts/build-som-core.sh "$target");;
        android-armv7|android-arm64)
            run=(docker run "${common[@]}" "${user[@]}" flxtr-android-builder:skyloft bash -c
                 'export ANDROID_NDK_HOME=$(ls -d "$ANDROID_HOME"/ndk/* | sort -V | tail -1); exec bash scripts/build-som-core.sh "$0"' "$target");;
        linux-x86_64)
            run=(docker run "${common[@]}" "${user[@]}" flxtr-desktop-builder:skyloft bash scripts/build-som-core.sh "$target");;
        windows-x86_64)
            mingw=$(ls -d "$storage"/build-cache/windows-sdk/llvm-mingw-*-ucrt-ubuntu-22.04-x86_64 2>/dev/null | sort -V | tail -1)
            [[ -n "$mingw" ]] || { echo 'llvm-mingw missing: run a Windows FlXtR build once.' | tee "$log"; failed+=("$target"); continue; }
            run=(docker run "${common[@]}" "${user[@]}" -v "$mingw:/opt/llvm-mingw:ro"
                 -e CC=/opt/llvm-mingw/bin/x86_64-w64-mingw32-clang -e OBJCOPY=/opt/llvm-mingw/bin/llvm-objcopy
                 -e NM=/opt/llvm-mingw/bin/llvm-nm -e STRIP=/opt/llvm-mingw/bin/llvm-strip
                 flxtr-desktop-builder:skyloft bash scripts/build-som-core.sh "$target");;
        *) echo "Unknown SOM core target: $target" >&2; exit 2;;
    esac
    if "${run[@]}" > "$log" 2>&1; then
        grep -E '^== (Core|SHA-256|Package)' "$log" || true
    else
        echo "FAILED: $target (last lines of $log):"
        tail -25 "$log"
        failed+=("$target")
    fi
done
if ((${#failed[@]})); then
    echo "SOM core targets that failed: ${failed[*]}"
    exit 1
fi
echo 'All requested SOM core targets built.'
