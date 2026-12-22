#!/usr/bin/env bash
# Install, update, inspect or roll back the standalone SOM Ultimate core on
# the Steam Link (from SkyLoft or any PC with SSH access to it).
#
#   som-core-steamlink.sh [--host root@IP] install PACKAGE.tar.gz [--as-proxy]
#   som-core-steamlink.sh [--host root@IP] update [testing|stable] [--as-proxy]
#   som-core-steamlink.sh [--host root@IP] status
#   som-core-steamlink.sh [--host root@IP] rollback [--dry-run]
#
# install   a steamlink-armv7 package from scripts/build-som-core.sh (or a
#           SkyLoft download). Puts som_ultimate_libretro.so beside the other
#           experimental cores and its .info file in RetroArch's info folder.
#           --as-proxy also swaps it in at som_ai_proxy_libretro.so, the path
#           FlXtR launches for the Turbo ROM (same exported API, so FlXtR's core
#           selection, bridges and the Android-style debug commands keep working).
# update    downloads the core channel's current Steam Link package from
#           GitHub (som-core-channel.json), checks its SHA-256, then installs.
# rollback  puts back every file the LAST install replaced (or moves a new
#           file aside), from the on-device .pre-somcore-<stamp> copies.
#
# Safety: device identity check; refused while RetroArch is running either
# core (never overwrite a running core); a read-only snapshot of cores,
# configs and saves (scripts/som-backup-steamlink.sh) before any change;
# upload to a temporary name, SHA-256 check on the device, atomic rename;
# every change recorded in cores/experimental/backups/som-core-deploy.txt.
# Saves (.srm), save states, ROMs and the SOM progress files are never
# written: the core reads the same files as before.
set -euo pipefail
cd "$(dirname "$0")/.."
host=root@100.124.74.13
if [[ ${1:-} == --host ]]; then host=$2; shift 2; fi
action=${1:-}; shift || true
E=/home/apps/retroarch/cores/experimental
INFO=/home/apps/retroarch/info
RECORD=$E/backups/som-core-deploy.txt
PROJECT=vatomalo/FlXtR-Steamlink
ssh_() { ssh -n -o BatchMode=yes -o ConnectTimeout=8 "$host" "$@"; }
usage() { sed -n 2,26p "$0"; exit 2; }

device_check() {
    local ident
    ident=$(ssh_ "uname -m; [ -d $E ] && echo layout-ok")
    case "$ident" in armv7l*layout-ok*) ;; *) echo "refusing: $host is not the expected Steam Link: $ident" >&2; exit 1;; esac
}
not_running() {
    local running
    running=$(ssh_ "ps | grep '[r]etroarch' | grep -c 'som_ai_proxy_libretro.so\|som_ultimate_libretro.so' || true")
    [[ "$running" == 0 ]] || { echo 'refusing: RetroArch is running a SOM core. Quit the game first (saves stay as they are).' >&2; exit 1; }
}

install_package() {
    local package=$1 as_proxy=$2 work stamp core sum
    [[ -f "$package" ]] || { echo "No such package: $package" >&2; exit 1; }
    if [[ -f "$package.sha256" ]]; then
        [[ $(sha256sum "$package" | cut -c1-64) == $(cut -c1-64 "$package.sha256") ]] || { echo 'Package checksum mismatch.' >&2; exit 1; }
    fi
    work=$(mktemp -d); trap 'rm -rf -- "$work"' RETURN
    tar -xzf "$package" -C "$work"
    core=$(find "$work" -name som_ultimate_libretro.so -print -quit)
    [[ -n "$core" ]] || { echo 'Package has no som_ultimate_libretro.so' >&2; exit 1; }
    local dir; dir=$(dirname "$core")
    (cd "$dir" && sha256sum -c --quiet SHA256SUMS) || { echo 'Package contents fail SHA256SUMS.' >&2; exit 1; }
    grep -qx 'target=steamlink-armv7' "$dir/BUILD.txt" || { echo 'Not a steamlink-armv7 package.' >&2; exit 1; }
    file "$core" | grep -q 'ARM, EABI5' || { echo 'Core is not an ARM EABI5 binary.' >&2; exit 1; }
    for forbidden in '*.smc' '*.sfc' '*.srm' '*.state*' 'som_heads.bin' 'som_hair_*.bin' 'som_cartwheel_frames.bin' 'som_weapon_masks*.bin'; do
        [[ -z $(find "$work" -name "$forbidden" -print -quit) ]] || { echo "Package contains $forbidden: refusing." >&2; exit 1; }
    done
    device_check
    not_running
    bash scripts/som-backup-steamlink.sh "$host" >/dev/null
    echo 'Snapshot of cores, configuration and saves written under ~/backups/som-steamlink/'
    stamp=$(date +%Y%m%d-%H%M%S)
    local version; version=$(sed -n 's/^version=//p' "$dir/BUILD.txt")
    ssh_ "mkdir -p $E/backups $INFO; echo '$stamp begin $version' >> $RECORD"
    put "$core" "$E/som_ultimate_libretro.so" 755 "$stamp" "$version"
    put "$dir/som_ultimate_libretro.info" "$INFO/som_ultimate_libretro.info" 644 "$stamp" "$version"
    if [[ $as_proxy == 1 ]]; then
        put "$core" "$E/som_ai_proxy_libretro.so" 755 "$stamp" "$version"
        echo 'FlXtR now launches the standalone core for the Turbo ROM.'
    fi
    ssh_ "echo '$stamp end $version' >> $RECORD"
    echo "Installed SOM Ultimate $version. It loads at the next game launch."
    echo "Roll back: bash scripts/som-core-steamlink.sh --host $host rollback"
}
put() {   # local remote mode stamp version
    local local_file=$1 remote=$2 mode=$3 stamp=$4 version=$5 sum remote_sum
    sum=$(sha256sum "$local_file" | cut -c1-64)
    scp -q -o BatchMode=yes "$local_file" "$host:$remote.somcore-new"
    remote_sum=$(ssh_ "sha256sum '$remote.somcore-new' | cut -c1-64")
    if [[ "$sum" != "$remote_sum" ]]; then
        ssh_ "rm -f '$remote.somcore-new'"; echo "refusing: checksum mismatch on the device for $remote" >&2; exit 1
    fi
    ssh_ "set -e; f='$remote'; n=\"\$f.somcore-new\"; old=none
          if [ -e \"\$f\" ]; then cp -p \"\$f\" \"\$f.pre-somcore-$stamp\"; old=\"\$f.pre-somcore-$stamp\"; fi
          chmod $mode \"\$n\"; mv -f \"\$n\" \"\$f\"
          echo \"$stamp file \$f $sum \$old $version\" >> $RECORD"
    echo "  $remote  $sum"
}

case "$action" in
    install)
        package=${1:-}; [[ -n "$package" ]] || usage; shift
        as_proxy=0; [[ ${1:-} == --as-proxy ]] && as_proxy=1
        install_package "$package" "$as_proxy";;
    update)
        channel=testing; as_proxy=0
        for arg in "$@"; do case "$arg" in testing|stable) channel=$arg;; --as-proxy) as_proxy=1;; *) usage;; esac; done
        tmp=$(mktemp -d); trap 'rm -rf -- "$tmp"' EXIT
        gh release download "som-core-channel-$channel" -R "$PROJECT" -p som-core-channel.json -D "$tmp"
        read -r tag file sum < <(python3 -c 'import json,sys
c=json.load(open(sys.argv[1]))
p=[p for p in c["packages"] if p["target"]=="steamlink-armv7"]
if not p: raise SystemExit("channel has no Steam Link package")
print(c["release"],p[0]["file"],p[0]["sha256"])' "$tmp/som-core-channel.json")
        gh release download "$tag" -R "$PROJECT" -p "$file" -D "$tmp"
        [[ $(sha256sum "$tmp/$file" | cut -c1-64) == "$sum" ]] || { echo 'Downloaded package checksum mismatch.' >&2; exit 1; }
        echo "$sum  $file" > "$tmp/$file.sha256"
        install_package "$tmp/$file" "$as_proxy";;
    status)
        ssh_ "for f in $E/som_ultimate_libretro.so $E/som_ai_proxy_libretro.so; do [ -e \$f ] && sha256sum \$f; done
              grep -a -o 'SOM Ultimate standalone [0-9A-Za-z.+-]*' $E/som_ultimate_libretro.so | head -1
              tail -n 12 $RECORD 2>/dev/null || echo 'no SOM core installs recorded'";;
    rollback)
        dry=0; [[ ${1:-} == --dry-run ]] && dry=1
        device_check
        [[ $dry == 1 ]] || not_running
        record=$(ssh_ "cat $RECORD 2>/dev/null" || true)
        last=$(printf '%s\n' "$record" | awk '$2=="begin"{s=$1} $2=="rolledback"{if($3==s)s=""} END{print s}')
        [[ -n "$last" ]] || { echo 'Nothing to roll back.'; exit 0; }
        printf '%s\n' "$record" | awk -v s="$last" '$1==s && $2=="file"' |
        while read -r when kind path sum old version; do
            case "$path" in $E/som_ultimate_libretro.so|$E/som_ai_proxy_libretro.so|$INFO/som_ultimate_libretro.info) ;;
                *) echo "skipping unexpected path: $path" >&2; continue;; esac
            if [[ $old == none ]]; then
                echo "move aside $path (new in install $when)"
                [[ $dry == 1 ]] || ssh_ "[ ! -e '$path' ] || mv -f '$path' '$path.rolled-back-$when'"
            else
                echo "restore $path from $old"
                [[ $dry == 1 ]] || ssh_ "set -e; [ -f '$old' ]; cp -p '$old' '$path.rollback-tmp'; mv -f '$path.rollback-tmp' '$path'"
            fi
        done
        [[ $dry == 1 ]] && { echo '(dry run: nothing changed)'; exit 0; }
        ssh_ "echo '$(date +%Y%m%d-%H%M%S) rolledback $last' >> $RECORD"
        echo "Rolled back install $last. Restart the game to load the previous core.";;
    *) usage;;
esac
