#!/usr/bin/env bash
# SOM Ultimate standalone Libretro core: the SOM proxy with the patched
# snes9x2005_plus linked INSIDE it (no backend .so, no FlXtR, no network).
#
#   scripts/build-som-core.sh TARGET [--out DIR]
#   TARGET: steamlink-armv7 | linux-x86_64 | android-armv7 | android-arm64 | windows-x86_64
#
# Toolchains: steamlink-armv7 sources the Steam Link SDK (STEAMLINK_SDK_PATH,
# /opt/steamlink-sdk or SkyLoft's toolchain store); android-* need
# ANDROID_NDK_HOME (NDK clang); windows-x86_64 needs x86_64-w64-mingw32-gcc;
# linux-x86_64 uses CC (default cc). On SkyLoft, scripts/build-skyloft-som-core.sh
# runs this inside the existing builder images.
#
# Output: DIR (default build/som-core/TARGET) with the core, its .info file,
# license notices, BUILD.txt and SHA256SUMS, plus
# dist/som-core/som-ultimate-VERSION-COMMIT-TARGET.tar.gz.
# Never packages a ROM, save, state or ROM-derived art.
set -euo pipefail
cd "$(dirname "$0")/.."
project=$PWD
target=${1:-}
shift || true
out=
while (($#)); do
    case "$1" in
        --out) out=$2; shift 2;;
        *) echo "Unknown argument: $1" >&2; exit 2;;
    esac
done
s9x_rev=a79dfe9047e7fec58808aefe48ad2bf499c7af11
version=$(tr -d ' \n' < packaging/som-core/VERSION)
# SOM_CORE_COMMIT: the full commit id when git cannot read the checkout
# (a container with only the work tree mounted).
full_commit=${SOM_CORE_COMMIT:-$(git rev-parse HEAD 2>/dev/null || echo unknown)}
commit=${full_commit:0:12}
dirty=${SOM_CORE_DIRTY:-}
if [[ -z ${SOM_CORE_COMMIT:-} ]] && git rev-parse --git-dir >/dev/null 2>&1 &&
   [[ -n "$(git status --porcelain -- src scripts/build-som-core.sh patches packaging/som-core)" ]]; then dirty=-dirty; fi
full_version="$version+$commit$dirty"

ext=so
case "$target" in
    steamlink-armv7)
        sdk=${STEAMLINK_SDK_PATH:-}
        for candidate in /opt/steamlink-sdk /opt/dockers/storage/toolchains/steamlink-sdk; do
            [[ -z "$sdk" && -f "$candidate/setenv.sh" ]] && sdk=$candidate
        done
        [[ -n "$sdk" && -f "$sdk/setenv.sh" ]] || { echo 'Steam Link SDK not found (STEAMLINK_SDK_PATH).' >&2; exit 1; }
        set +u; source "$sdk/setenv.sh"; set -u
        s9x_opt="-O3 -fomit-frame-pointer -march=armv7-a -mtune=cortex-a9 -mfpu=neon -mfloat-abi=hard -marm"
        proxy_opt="-Os"
        libs="-ldl -lm -lpthread";;
    linux-x86_64)
        CC=${CC:-cc}; STRIP=${STRIP:-strip}
        s9x_opt="-O3 -fomit-frame-pointer"; proxy_opt="-Os"
        libs="-ldl -lm -lpthread";;
    android-armv7|android-arm64)
        ndk=${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}
        [[ -n "$ndk" && -d "$ndk" ]] || { echo 'Set ANDROID_NDK_HOME to the NDK.' >&2; exit 1; }
        bin=$(echo "$ndk"/toolchains/llvm/prebuilt/*/bin)
        if [[ $target == android-armv7 ]]; then
            CC="$bin/armv7a-linux-androideabi21-clang"
            s9x_opt="-O3 -fomit-frame-pointer -march=armv7-a -mfpu=neon -mfloat-abi=softfp -marm"
        else
            CC="$bin/aarch64-linux-android21-clang"
            s9x_opt="-O3 -fomit-frame-pointer"
        fi
        STRIP="$bin/llvm-strip"; OBJCOPY="$bin/llvm-objcopy"; NM="$bin/llvm-nm"
        proxy_opt="-Os"; libs="-ldl -lm -llog";;
    windows-x86_64)
        CC=${CC:-x86_64-w64-mingw32-gcc}; STRIP=${STRIP:-x86_64-w64-mingw32-strip}
        OBJCOPY=${OBJCOPY:-x86_64-w64-mingw32-objcopy}; NM=${NM:-x86_64-w64-mingw32-nm}
        s9x_opt="-O3 -fomit-frame-pointer"; ext=dll
        proxy_opt="-Os -D_WIN32_WINNT=0x0601"     # Windows 7: older MinGW hides inet_pton otherwise
        libs="-lm -static-libgcc -Wl,-Bstatic -lpthread -Wl,-Bdynamic -lws2_32 -liphlpapi";;
    *) echo 'TARGET: steamlink-armv7 | linux-x86_64 | android-armv7 | android-arm64 | windows-x86_64' >&2; exit 2;;
esac
cc0=${CC%% *}                 # the SDK's CC carries --sysroot flags
OBJCOPY=${OBJCOPY:-${cc0%gcc}objcopy}; NM=${NM:-${cc0%gcc}nm}
[[ "$OBJCOPY" == */* || -n "$(command -v "$OBJCOPY" 2>/dev/null)" ]] || OBJCOPY=objcopy
[[ "$NM" == */* || -n "$(command -v "$NM" 2>/dev/null)" ]] || NM=nm
STRIP=${STRIP:-strip}

out=${out:-$project/build/som-core/$target}
work=$project/build/som-core/.work-$target
rm -rf -- "$work" "$out"
mkdir -p "$work/src" "$work/obj" "$out" "$project/dist/som-core"
echo "== SOM Ultimate core $full_version for $target"
echo "== CC: $($CC --version | head -1)"

# 1. The pinned emulator source: the archive kept beside published cores, or
#    the exact commit from upstream (the commit id is its integrity check).
archive=$project/dist/core-sources/snes9x2005-$s9x_rev.tar.gz
if [[ -f "$archive" ]]; then
    tar -xzf "$archive" -C "$work/src" --strip-components=1
    git -C "$work/src" init -q   # its own repository: git apply paths stay relative to it
else
    git -C "$work/src" init -q
    git -C "$work/src" fetch -q --depth 1 https://github.com/libretro/snes9x2005.git "$s9x_rev"
    git -C "$work/src" checkout -q --detach FETCH_HEAD
    [[ $(git -C "$work/src" rev-parse HEAD) == "$s9x_rev" ]] || { echo 'snes9x2005 commit mismatch' >&2; exit 1; }
fi
# 2. Every FlXtR patch, in name order (same as scripts/build-cores.sh).
for patch in "$project"/patches/snes9x2005-*.patch; do
    (cd "$work/src" && git apply "$patch") || { echo "Patch failed: $patch" >&2; exit 1; }
done
# 3. Compile the emulator (blargg APU = snes9x2005_plus).
sources=(c4 c4emu cheats2 cheats clip cpu cpuexec cpuops data dma dsp1 fxemu fxinst gfx
    getset globals memmap obc1 ppu sa1 sa1cpu sdd1 sdd1emu seta010 seta011 seta018 seta
    spc7110 spc7110dec srtc tile apu_blargg)
s9x_flags="$s9x_opt -w -fPIC -fno-strict-aliasing -fwrapv -DNDEBUG -DLOAD_FROM_MEMORY -DLAGFIX -DUSE_BLARGG_APU -DINLINE=inline -D__LIBRETRO__ -I$work/src/source -I$work/src -I$work/src/libretro-common/include"
pids=()
for name in "${sources[@]}"; do
    $CC $s9x_flags -c "$work/src/source/$name.c" -o "$work/obj/$name.o" &
    pids+=($!)
    if ((${#pids[@]} >= ${JOBS:-4})); then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi
done
$CC $s9x_flags -c "$work/src/libretro.c" -o "$work/obj/libretro.o"
for pid in "${pids[@]}"; do wait "$pid"; done
# 4. Rename the emulator's retro_* to s9x_retro_* in every object (objcopy
#    works the same on ELF and COFF), then archive them.
"$NM" -g --defined-only "$work"/obj/*.o | awk 'NF>=3{print $NF}' | sed 's/^_//' |
    grep -E '^retro_' | sort -u | awk '{print $1" s9x_"$1}' > "$work/rename.txt"
[[ $(wc -l < "$work/rename.txt") -ge 25 ]] || { echo 'Too few retro_* symbols in the emulator objects' >&2; exit 1; }
mkdir -p "$work/renamed"
# PE objects list their dllexport names in a .drectve section, by the old
# names: drop it, so the backend exports nothing and needs no retro_flxtr_*.
rename_extra=()
[[ $target == windows-x86_64 ]] && rename_extra=(--remove-section=.drectve)
for object in "$work"/obj/*.o; do
    "$OBJCOPY" --redefine-syms="$work/rename.txt" "${rename_extra[@]}" "$object" "$work/renamed/$(basename "$object")"
done
AR=${AR:-${cc0%gcc}ar}
[[ "$AR" == */* || -n "$(command -v "$AR" 2>/dev/null)" ]] || AR=ar
[[ $target == windows-x86_64 || $target == android-* ]] && AR=${AR_OVERRIDE:-$(dirname "$NM")/llvm-ar}
rm -f "$work/libs9x-backend.a"
"$AR" rcs "$work/libs9x-backend.a" "$work"/renamed/*.o
# 5. The proxy with the built-in backend; only the libretro API and the
#    proxy's own flxtr_som_ai_* debugging entry points are exported.
core=som_ultimate_libretro.$ext
cat > "$work/exports.map" <<'MAP'
{ global: retro_*; flxtr_som_ai_*; local: *; };
MAP
link_flags="-Wl,--version-script=$work/exports.map"
# PE: RETRO_API marks the exports (__declspec(dllexport)), so nothing else is exported.
[[ $target == windows-x86_64 ]] && link_flags=""
# The play-together server of whoever builds (address:port): filled in on the
# Net page. The file is never in git, and such a package is never published.
server=$(head -1 "$project/build/som-server.txt" 2>/dev/null | tr -d '[:space:]' || true)
if [[ -n $server ]]; then
    [[ $server =~ ^[0-9.]+:[0-9]+$ ]] || { echo "build/som-server.txt: want ADDRESS:PORT" >&2; exit 1; }
    server_flag="-DSOM_DEFAULT_SERVER=\"$server\""; echo "== Private build: the Net page's server is filled in"
else server_flag="-DSOM_DEFAULT_SERVER=\"\""; fi
$CC $proxy_opt -std=c99 -Wall -Wextra -Werror -fPIC -shared \
    -DSOM_STATIC_BACKEND "-DSOM_CORE_VERSION=\"$full_version\"" "$server_flag" \
    src/som_ai_proxy.c "$work/libs9x-backend.a" -o "$out/$core" $link_flags $libs
"$STRIP" --strip-unneeded "$out/$core"
# 6. Prove it is standalone: exactly the libretro API, no backend path.
exports=$("$NM" -D --defined-only "$out/$core" 2>/dev/null | awk '{print $NF}' | sort -u || true)
if [[ $ext == so ]]; then
    bad=$(printf '%s\n' "$exports" | grep -v -E '^(retro_|flxtr_som_ai_)' | grep -v '^$' || true)
    [[ -z "$bad" ]] || { echo "Unexpected exports:"; echo "$bad"; exit 1; } >&2
    if printf '%s\n' "$exports" | grep -q '^s9x_'; then echo 'Backend symbols leaked' >&2; exit 1; fi
    for required in retro_init retro_run retro_load_game retro_serialize retro_get_memory_data retro_get_system_info; do
        printf '%s\n' "$exports" | grep -qx "$required" || { echo "Missing export $required" >&2; exit 1; }
    done
fi
if grep -a -q 'snes9x2005_plus_libretro.so\|snes9x2005_plus_flxtr_libretro.so' "$out/$core"; then
    echo 'The core still names an external SNES backend' >&2; exit 1
fi
# 7. Metadata, notices, checksums.
sed -e "s/@VERSION@/$full_version/" packaging/som-core/som_ultimate_libretro.info.in > "$out/som_ultimate_libretro.info"
cp packaging/som-core/README.md packaging/som-core/CONTROLS.md packaging/som-core/CHANGELOG.md "$out/"
cp LICENSE "$out/LICENSE-SOM-ULTIMATE.txt"
sed -n "1,/\*\//p" src/vendor/qrcodegen.h > "$out/LICENSE-QRCODEGEN.txt"
cp "$work/src/copyright" "$out/LICENSE-SNES9X.txt"
sha=$(sha256sum "$out/$core" | awk '{print $1}')
cat > "$out/BUILD.txt" <<INFO
name=SOM Ultimate
core=$core
version=$full_version
target=$target
commit=$full_commit$dirty
built_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)
backend=snes9x2005_plus (built in) $s9x_rev
backend_patches=$(cd "$project" && ls patches/snes9x2005-*.patch | xargs -n1 basename | tr '\n' ' ')
compiler=$($CC --version | head -1)
supported_rom=Secret of Mana Turbo (fingerprint $(grep -o 'SOM_TURBO_PROFILE_ROM UINT64_C(0x[0-9a-f]*)' src/som_ai_proxy.c | grep -o '0x[0-9a-f]*'))
sha256=$sha
private_server=$([[ -n $server ]] && echo yes || echo no)
INFO
(cd "$out" && sha256sum -- * | grep -v ' SHA256SUMS$' > SHA256SUMS)
tarball=$project/dist/som-core/som-ultimate-$version-$commit$dirty-$target.tar.gz   # no "+" in asset names
tar -czf "$tarball" -C "$(dirname "$out")" "$(basename "$out")"
sha256sum "$tarball" | sed "s#  .*/#  #" > "$tarball.sha256"
file "$out/$core" 2>/dev/null || true
echo "== Core:    $out/$core"
echo "== SHA-256: $sha"
echo "== Package: $tarball"
