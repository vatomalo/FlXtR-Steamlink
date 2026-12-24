#!/bin/sh
# Full-package releases update all packaged binaries and assets; shell releases remain supported.
set -eu
cd "$(dirname "$0")"
umask 077
base=https://github.com/vatomalo/FlXtR-Steamlink/releases
mkdir .update-lock 2>/dev/null || { echo 'Another update is active (remove .update-lock if a power loss left it behind).'; exit 1; }
cleanup() { rm -f .update-manifest .update-package-manifest .update-package .update-executable .update-backup .update-lock/package-sha256; rm -rf .update-lock/stage; rmdir .update-lock; }
trap cleanup 0
trap 'exit 1' 1 2 15
fetch() {
    # ulimit also bounds servers with missing/misleading Content-Length.
    (ulimit -f 2048; curl -fsSL --proto '=https' --proto-redir '=https' \
        --cacert certs/cacert.pem --connect-timeout 5 --max-time 25 \
        --max-redirs 5 "$1" -o "$2")
}
# New full-package channel, using a separately signed-off immutable release tag.
# A missing package release falls back to the original shell update channel.
if fetch "$base/latest/download/package-manifest.txt" .update-package-manifest; then
    [ "$(wc -c < .update-package-manifest)" -le 256 ] || exit 1
    package_version=$(sed -n 's/^version=//p' .update-package-manifest)
    package_sha=$(sed -n 's/^sha256=//p' .update-package-manifest)
    case "$package_version" in ''|*[!a-f0-9]*) exit 1;; esac
    case "$package_sha" in ''|*[!a-f0-9]*) exit 1;; esac
    [ "${#package_version}" -eq 40 ] && [ "${#package_sha}" -eq 64 ] || exit 1
    music_complete=1
    proxy_complete=1
    karaoke_complete=1
    karaoke_files='karaoke-run.sh karaoke-guide-fetch.sh karaoke-mic'
    if [ -f assets/karaoke-required-v1 ]; then
        for part in $karaoke_files; do
            [ -s "$part" ] || karaoke_complete=0
        done
    fi
    if [ -f assets/som-ai-proxy-required-v1 ]; then
        expected_proxy=$(cat .installed-proxy-sha256 2>/dev/null || true)
        actual_proxy=
        if [ -n "$expected_proxy" ] && [ -f /home/apps/retroarch/cores/experimental/som_ai_proxy_libretro.so ]; then
            actual_proxy=$(sha256sum /home/apps/retroarch/cores/experimental/som_ai_proxy_libretro.so | cut -d ' ' -f1)
        fi
        [ -n "$expected_proxy" ] && [ "$expected_proxy" = "$actual_proxy" ] || proxy_complete=0
    fi
    if [ -f assets/music-required-v1 ]; then
        [ -x greenlink-audio ] && [ -f tools/music.py ] &&
        [ -f scripts/music-runtime.sh ] && [ -x music-runtime/usr/bin/python3 ] || music_complete=0
    fi
    if [ -f assets/handoff-required-v1 ]; then
        [ -x greenlink-handoff-game ] && [ -f tools/handoff.py ] && [ -f tools/rom_transfer.py ] &&
        [ -f cores/gambatte_handoff_libretro.so ] && [ -f cores/gambatte-handoff.json ] && [ -f cores/fceumm_handoff_libretro.so ] && [ -f cores/fceumm-handoff.json ] || music_complete=0
    fi
    if [ -f assets/tailscale-required-v1 ]; then
        [ -f tools/tailscale_link.py ] && [ -f tailscale-arm.json ] || music_complete=0
    fi
    if [ "$music_complete" -eq 1 ] && [ "$proxy_complete" -eq 1 ] && [ "$karaoke_complete" -eq 1 ] &&
       [ -f .installed-package-version ] &&
       [ "$(cat .installed-package-version)" = "$package_version" ] &&
       [ -s .installed-package-sha256 ] &&
       sha256sum -c .installed-package-sha256 >/dev/null 2>&1; then
        echo 'Complete package already up to date.'; exit 0
    fi
    # The package is bounded independently of the original shell-only executable.
    (ulimit -f 65536; curl -fsSL --proto '=https' --proto-redir '=https' \
        --cacert certs/cacert.pem --connect-timeout 10 --max-time 300 \
        --max-redirs 5 "$base/download/package-$package_version/greenlink.tgz" -o .update-package) || exit 1
    [ "$(wc -c < .update-package)" -le 33554432 ] || exit 1
    echo "$package_sha  .update-package" | sha256sum -c - || exit 1
    mkdir .update-lock/stage
    tar -tzf .update-package | while IFS= read -r entry; do
        case "$entry" in greenlink/*) ;; *) echo "Unsafe package entry: $entry" >&2; exit 1;; esac
        case "$entry" in *../*|*/../*|/*) echo "Unsafe archive path" >&2; exit 1;; esac
    done
    tar -xzf .update-package -C .update-lock/stage
    staged=.update-lock/stage/greenlink
    [ -x "$staged/greenlink" ] && [ -x "$staged/greenlink-catalog" ] || exit 1
    [ "$("$staged/greenlink" --version)" = "$package_version" ] || exit 1
    [ "$("$staged/greenlink-catalog" --version)" = "$package_version" ] || { echo "Catalog worker version does not match package" >&2; exit 1; }
    if [ -f "$staged/assets/karaoke-required-v1" ]; then
        for part in $karaoke_files; do
            [ -s "$staged/$part" ] || { echo "Package is missing $part." >&2; exit 1; }
        done
    fi
    if [ -f "$staged/assets/som-ai-proxy-required-v1" ]; then
        proxy_source=$staged/cores/experimental/som_ai_proxy_libretro.so
        proxy_dest=/home/apps/retroarch/cores/experimental/som_ai_proxy_libretro.so
        [ -f "$proxy_source" ] || { echo 'Package requires the SoM proxy but does not contain it.' >&2; exit 1; }
        if ps | grep '[r]etroarch.exec' | grep -q 'som_ai_proxy_libretro.so'; then
            echo 'Cannot update the SoM proxy while RetroArch has it loaded; close the game and retry.' >&2
            exit 1
        fi
        mkdir -p "$(dirname "$proxy_dest")"
    fi
    # Keep old shell for recovery; copy only package-controlled files.
    # Locally downloaded ROMs, settings and private catalog files remain untouched.
    cp greenlink .update-backup
    for part in greenlink greenlink-catalog greenlink-player greenlink-download greenlink-audio greenlink-resolver player-menu-v1 greenlink-handoff-game; do
        if [ -f "$staged/$part" ]; then cp "$staged/$part" "./$part.new" && chmod 755 "./$part.new" && mv -f "./$part.new" "./$part"; fi
    done
    if [ -f "$staged/cores/experimental/som_ai_proxy_libretro.so" ]; then
        proxy_source=$staged/cores/experimental/som_ai_proxy_libretro.so
        proxy_dest=/home/apps/retroarch/cores/experimental/som_ai_proxy_libretro.so
        if [ -f "$proxy_dest" ]; then
            proxy_backup="$proxy_dest.pre-package-$package_version"
            [ -e "$proxy_backup" ] || cp -p "$proxy_dest" "$proxy_backup"
        fi
        cp "$proxy_source" "$proxy_dest.new"
        chmod 755 "$proxy_dest.new"
        mv -f "$proxy_dest.new" "$proxy_dest"
        sha256sum "$proxy_dest" | cut -d ' ' -f1 >.installed-proxy-sha256.new
        mv -f .installed-proxy-sha256.new .installed-proxy-sha256
    fi
    for part in assets certs music-runtime; do
        # Python bytecode validates source mtimes; preserve them on installation.
        if [ -d "$staged/$part" ]; then mkdir -p "$part"; cp -pR "$staged/$part/." "$part/"; fi
    done
    if [ -f "$staged/moonlight/SHA256SUMS" ]; then
        (cd "$staged/moonlight" && sha256sum -c SHA256SUMS) || exit 1
        mkdir -p moonlight
        for part in moonlight flxtr-audio-test LICENSE BUILD.txt SHA256SUMS; do
            cp "$staged/moonlight/$part" "moonlight/$part.new" && mv -f "moonlight/$part.new" "moonlight/$part"
        done
    fi
    for part in scripts/music-runtime.sh scripts/music-qjs.sh tools/music.py tools/psp_core.py tools/som_core.py tools/rom_assets.py tools/state_guard.py tools/rom_music.py tools/samba_install.py tools/usb_setup.py tools/usb_mount_template.sh tools/handoff.py tools/rom_transfer.py tools/tailscale_link.py; do
        if [ -f "$staged/$part" ]; then
            mkdir -p "$(dirname "$part")"
            cp "$staged/$part" "$part.new" && chmod 755 "$part.new" && mv -f "$part.new" "$part"
        fi
    done
    # Only our two optional cores; leave the user's RetroArch core tree untouched.
    if [ -d "$staged/cores" ]; then
        mkdir -p cores
        for part in snes9x2005_flxtr_libretro.so mame2003_plus_flxtr_libretro.so SNES9X-LICENSE.txt MAME2003-PLUS-LICENSE.md snes9x2005-build.txt mame2003-plus-build.txt gambatte_handoff_libretro.so gambatte-handoff.json GAMBATTE-COPYING.txt fceumm_handoff_libretro.so fceumm-handoff.json FCEUMM-COPYING.txt; do
            if [ -f "$staged/cores/$part" ]; then
                cp "$staged/cores/$part" "cores/$part.new" && mv -f "cores/$part.new" "cores/$part"
            fi
        done
    fi
    if [ -f "$staged/retroarch-libs/libSDL2-2.0.so.0" ]; then
        mkdir -p retroarch-libs
        for part in libSDL2-2.0.so.0 SDL2-LICENSE.txt; do
            cp "$staged/retroarch-libs/$part" "retroarch-libs/$part.new" && mv -f "retroarch-libs/$part.new" "retroarch-libs/$part"
        done
    fi
    for part in moonlight-run.sh $karaoke_files deceptive-dice.sh deceptive-dice-release.conf update.sh greenlink.sh power-activity.sh controller-idle.sh samba-run.sh samba-server.sh reset-scummvm-config.sh samba-paths.so samba-packages.json tailscale-arm.json toc.txt catalog.tsv WABT-LICENSE.txt LIBRETRO-API-LICENSE.txt; do
        if [ -f "$staged/$part" ]; then cp "$staged/$part" "./$part.new" && mv -f "./$part.new" "./$part"; fi
    done
    mv -f .update-backup greenlink.previous
    # A manual install can replace binaries while leaving the version marker.
    # Record hashes from the verified archive, then verify what is on disk.
    (cd "$staged"; for part in greenlink greenlink-catalog greenlink-player greenlink-download greenlink-audio greenlink-resolver player-menu-v1 greenlink.sh power-activity.sh update.sh controller-idle.sh $karaoke_files assets/karaoke-required-v1 retroarch-libs/libSDL2-2.0.so.0 cores/snes9x2005_flxtr_libretro.so cores/mame2003_plus_flxtr_libretro.so greenlink-handoff-game tools/handoff.py tools/rom_transfer.py tools/tailscale_link.py tailscale-arm.json cores/gambatte_handoff_libretro.so cores/gambatte-handoff.json cores/fceumm_handoff_libretro.so cores/fceumm-handoff.json; do
        if [ -f "$part" ]; then sha256sum "$part"; fi
    done
    for part in scripts/music-runtime.sh scripts/music-qjs.sh tools/music.py tools/psp_core.py tools/som_core.py tools/rom_assets.py tools/state_guard.py tools/rom_music.py tools/samba_install.py tools/usb_setup.py tools/usb_mount_template.sh; do
        if [ -f "$part" ]; then sha256sum "$part"; fi
    done
    if [ -d music-runtime ]; then find music-runtime -type f -exec sha256sum {} \;; fi
    ) >.update-lock/package-sha256
    sha256sum -c .update-lock/package-sha256 || exit 1
    mv -f .update-lock/package-sha256 .installed-package-sha256
    printf '%s\n' "$package_version" >.installed-package-version
    sync
    echo "Installed complete FlXtR package $package_version."
    exit 0
fi
if ! fetch "$base/latest/download/shell-manifest.txt" .update-manifest; then
    echo 'Update check unavailable. Keeping installed shell.'; exit 1
fi
[ "$(wc -c < .update-manifest)" -le 256 ] || exit 1
version=$(sed -n 's/^version=//p' .update-manifest)
sha=$(sed -n 's/^sha256=//p' .update-manifest)
case "$version" in ''|*[!a-f0-9]*) exit 1;; esac
case "$sha" in ''|*[!a-f0-9]*) exit 1;; esac
[ "${#version}" -eq 40 ] && [ "${#sha}" -eq 64 ] || exit 1
installed=$(./greenlink --version 2>/dev/null || true)
if [ "$installed" = "$version" ]; then echo 'Already up to date.'; exit 0; fi
echo "Downloading shell $version"
fetch "$base/download/shell-$version/greenlink" .update-executable
echo "$sha  .update-executable" | sha256sum -c - || exit 1
[ "$(od -An -tx1 -N4 .update-executable | tr -d ' \n')" = 7f454c46 ] || exit 1
chmod 755 .update-executable
# Confirms the binary can start with this device's libraries before replacing it.
[ "$(./.update-executable --version)" = "$version" ] || exit 1
cp greenlink .update-backup
mv -f .update-backup greenlink.previous
mv -f .update-executable greenlink
sync
echo "Installed $version. Previous shell saved as greenlink.previous."
exit 0
