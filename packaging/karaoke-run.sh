#!/bin/sh
# Run the portable UltraStar player with the same library used by MTV imports.
set -eu
cd "$(dirname "$0")"
app="$(pwd)/ultrastardx"
[ -x "$app/run.sh" ] || exit 1
mkdir -p "$app/songs"

# Set up an attached SingStar receiver and preserve existing channel assignments.
receiver=$(awk '/USB-Audio - Wireless Mic #[0-9]+/ {
    card=$1
    sub(/^.*USB-Audio - /, "")
    printf "%s: USB Audio (hw:%d,0)", $0, card
    exit
}' /proc/asound/cards 2>/dev/null || true)
config="$app/config.ini"
# Settings > Karaoke > Microphone on TV also decides for UltraStar.
mic=$(sed -n 's/^karaoke_mic=\([0-9]*\)$/\1/p' settings.cfg 2>/dev/null || true)
case "$mic" in '') passthrough=;; 0) passthrough=Off;; *) passthrough=On;; esac
if [ -n "$receiver" ]; then
    touch "$config"
    temp=$(mktemp "$app/.config.ini.XXXXXX")
    trap 'rm -f "$temp"' 0
    trap 'exit 1' 1 2 15
    awk -v receiver="$receiver" -v passthrough="$passthrough" '
        BEGIN {
            next_slot=1
            receiver_name=device_name(receiver)
        }
        {
            sub(/\r$/, "")
            if (/^\[/) {
                if (record) add_receiver()
                if (sound) add_passthrough()
                sound=(tolower($0)=="[sound]")
                record=(tolower($0)=="[record]")
                if (record) seen_record=1
            }
            if (record && tolower($0) ~ /^(devicename|channel[0-9]+)\[[0-9]+\][ \t]*=/) {
                slot=$0
                sub(/^[^[]*\[/, "", slot)
                sub(/\].*$/, "", slot)
                if (slot+0>=next_slot) next_slot=slot+1

                if (tolower($0) ~ /^devicename/) {
                    name=$0
                    sub(/^[^=]*=[ \t]*/, "", name)
                    if (device_name(name)==receiver_name) {
                        configured=1
                        print "DeviceName[" slot "]=" receiver
                        next
                    }
                }
            }
            if (sound && passthrough && tolower($0) ~ /^voicepassthrough[ \t]*=/) next
            print
        }
        END {
            if (sound) add_passthrough()
            if (!passed && passthrough) {
                if (record) { add_receiver(); record=0 }
                print "[Sound]"
                add_passthrough()
            }
            if (!seen_record) {
                print "[Record]"
                record=1
            }
            if (record) add_receiver()
        }
        function add_passthrough() {
            if (passthrough) print "VoicePassthrough=" passthrough
            passed=1
        }
        function device_name(value) {
            sub(/ \(hw:[0-9]+,0\)$/, "", value)
            return value
        }
        function add_receiver() {
            if (configured) return
            print "DeviceName[" next_slot "]=" receiver
            print "Channel1[" next_slot "]=1"
            print "Channel2[" next_slot "]=2"
            configured=1
        }
    ' "$config" > "$temp"
    if cmp -s "$temp" "$config"; then rm -f "$temp"; else mv -f "$temp" "$config"; fi
    trap - 0 1 2 15
fi
exec "$app/run.sh" -Joypad -ConfigFile "$config" -SongPath "$app/songs"
