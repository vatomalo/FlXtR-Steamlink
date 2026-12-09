#!/bin/sh
# Ask SkyLoft for the sing guide of a YouTube karaoke video and wait while it
# is made. The player picks karaoke-guides/<id>.flxguide up as soon as it lands.
# Usage: karaoke-guide-fetch.sh VIDEO_ID 'Video title' [--ultrastar]
cd "$(dirname "$0")"
id=$1 title=$2
case "$id" in ''|*[!A-Za-z0-9_-]*) exit 2;; esac
[ "${#id}" -eq 11 ] || exit 2
server=$(head -n 1 karaoke-guides.url 2>/dev/null)
[ -n "$server" ] || server=http://100.69.7.81:43940
mkdir -p karaoke-guides
mode=guide
out=karaoke-guides/$id.flxguide
if [ "$3" = --ultrastar ]; then
    mode=ultrastar
    [ -x ultrastardx/run.sh ] || exit 0
    mkdir -p ultrastardx/songs || exit 1
    out=ultrastardx/songs/mtv-$id
    [ -d "$out" ] && exit 0
else
    [ -s "$out" ] && exit 0
fi
lock=karaoke-guides/$id.$mode.lock
mkdir "$lock" 2>/dev/null || exit 0
part=$lock/download
song=
trap 'rm -f "$part"; if [ -n "$song" ]; then rm -f "$song/song.txt" "$song/audio.mp3" "$song/video.mp4"; rmdir "$song"; fi; rmdir "$lock"' 0
trap 'exit 1' HUP INT TERM
ask() {
    # Tailscale runs in userspace here: reach SkyLoft through its SOCKS proxy.
    curl -s -G --connect-timeout 8 -m 180 "$@" --data-urlencode "title=$title" -o "$part" -w '%{http_code}' "$server/$mode/$id"
}
tries=0
while [ "$tries" -lt 90 ]; do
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
                mv -f "$part" "$out" || exit 1
                echo "$(date '+%H:%M:%S') $id guide ready"
                exit 0
            fi
            exit 1;;
        202) sleep 10;;
        404) echo "$(date '+%H:%M:%S') $id no $mode: $(cat "$part" 2>/dev/null)"; exit 0;;
        *) sleep 20;;
    esac
done
echo "$(date '+%H:%M:%S') $id gave up waiting"
