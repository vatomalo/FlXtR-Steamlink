#!/bin/sh
# Ask SkyLoft for the sing guide of a YouTube karaoke video and wait while it
# is made. The player picks karaoke-guides/<id>.flxguide up as soon as it lands.
# Usage: karaoke-guide-fetch.sh VIDEO_ID 'Video title'
cd "$(dirname "$0")"
id=$1 title=$2
case "$id" in ''|*[!A-Za-z0-9_-]*) exit 2;; esac
[ "${#id}" -eq 11 ] || exit 2
server=$(head -n 1 karaoke-guides.url 2>/dev/null)
[ -n "$server" ] || server=http://100.69.7.81:43940
mkdir -p karaoke-guides
out=karaoke-guides/$id.flxguide
[ -s "$out" ] && exit 0
mkdir "karaoke-guides/$id.lock" 2>/dev/null || exit 0
trap 'rm -f "$out.part"; rmdir "karaoke-guides/$id.lock"' 0
ask() {
    # Tailscale runs in userspace here: reach SkyLoft through its SOCKS proxy.
    curl -s -G -m 25 $1 --data-urlencode "title=$title" -o "$out.part" -w '%{http_code}' "$server/guide/$id"
}
tries=0
while [ "$tries" -lt 90 ]; do
    tries=$((tries + 1))
    code=$(ask "--socks5-hostname 127.0.0.1:43928")
    [ "$code" = 000 ] && code=$(ask "")
    case "$code" in
        200)
            if [ "$(head -n 1 "$out.part")" = FLXTR-KARAOKE-1 ]; then
                mv -f "$out.part" "$out"
                echo "$(date '+%H:%M:%S') $id guide ready"
                exit 0
            fi
            exit 1;;
        202) sleep 10;;
        404) echo "$(date '+%H:%M:%S') $id no guide: $(cat "$out.part" 2>/dev/null)"; exit 0;;
        *) sleep 20;;
    esac
done
echo "$(date '+%H:%M:%S') $id gave up waiting"
