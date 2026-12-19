#!/bin/sh
# Ask SkyLoft for the sing guide of a YouTube karaoke video and wait while it
# is made. The player picks karaoke-guides/<id>.flxguide up as soon as it lands.
# Usage: karaoke-guide-fetch.sh VIDEO_ID 'Video title' [--ultrastar|--mandarin]
cd "$(dirname "$0")"
id=$1 title=$2
case "$id" in ''|*[!A-Za-z0-9_-]*) exit 2;; esac
[ "${#id}" -eq 11 ] || exit 2
server=$(head -n 1 karaoke-guides.url 2>/dev/null)
[ -n "$server" ] || server=http://100.69.7.81:43940
mkdir -p karaoke-guides
mode=guide
timeout=20
language=
out=karaoke-guides/$id.flxguide
if [ "$3" = --ultrastar ]; then
    mode=ultrastar
    timeout=180
    [ -x ultrastardx/run.sh ] || exit 0
    mkdir -p ultrastardx/songs || exit 1
    out=ultrastardx/songs/mtv-$id
    [ -d "$out" ] && exit 0
else
    if [ "$3" = --mandarin ]; then language=zh; fi
    if [ -s "$out" ] && { [ -z "$language" ] || grep -q '^R[[:space:]]' "$out"; }; then exit 0; fi
fi
lock=karaoke-guides/$id.$mode.lock
# A power cut leaves the lock behind; it would block this song for good.
find "$lock" -maxdepth 0 -mmin +90 -exec rm -rf {} \; 2>/dev/null
mkdir "$lock" 2>/dev/null || exit 0
part=$lock/download
song=
failed=$out.failed
[ "$mode" != guide ] || rm -f "$failed"
trap 'rm -f "$part" "$lock/failure"; if [ -n "$song" ]; then rm -f "$song/song.txt" "$song/audio.mp3" "$song/video.mp4"; rmdir "$song"; fi; rmdir "$lock"' 0
trap 'exit 1' 1 2 15
ask() {
    # Tailscale runs in userspace here: reach SkyLoft through its SOCKS proxy.
    if [ -n "$language" ]; then set -- "$@" --data-urlencode "language=$language"; fi
    if result=$(curl -s -G --connect-timeout 5 -m "$timeout" "$@" --data-urlencode "title=$title" -o "$part" -w '%{http_code}' "$server/$mode/$id"); then
        printf '%s' "$result"
    else
        printf 000
    fi
}
fail() {
    echo "$(date '+%H:%M:%S') $id no $mode: $1"
    if [ "$mode" = guide ]; then
        printf '%s\n' "$1" > "$lock/failure" && mv -f "$lock/failure" "$failed"
    fi
    exit 1
}
tries=0
errors=0
while [ "$tries" -lt 180 ]; do
    tries=$((tries + 1))
    code=$(ask --socks5-hostname 127.0.0.1:43928)
    [ "$code" = 000 ] && code=$(ask)
    case "$code" in
        200)
            if [ "$mode" = ultrastar ]; then
                song=$(mktemp -d "ultrastardx/songs/.mtv-$id.XXXXXX") || exit 1
                for member in song.txt audio.mp3 video.mp4; do
                    tar -xOf "$part" "$member" > "$song/$member" && [ -s "$song/$member" ] || exit 1
                done
                mv "$song" "$out" || exit 1
                song=
                echo "$(date '+%H:%M:%S') $id added to UltraStar"
                exit 0
            fi
            if [ "$(head -n 1 "$part")" = FLXTR-KARAOKE-1 ]; then
                if [ -n "$language" ] && ! grep -q '^R[[:space:]]' "$part"; then
                    fail 'guide has no Mandarin pinyin'
                fi
                mv -f "$part" "$out" || exit 1
                echo "$(date '+%H:%M:%S') $id guide ready"
                exit 0
            fi
            fail 'invalid guide received';;
        202)
            errors=0
            if [ "$tries" -lt 8 ]; then sleep 2; else sleep 5; fi;;
        404) fail "$(head -c 512 "$part" 2>/dev/null)";;
        *)
            errors=$((errors + 1))
            [ "$errors" -lt 4 ] || fail "cannot reach guide service (HTTP $code)"
            sleep 3;;
    esac
done
fail 'timed out waiting for SkyLoft'
