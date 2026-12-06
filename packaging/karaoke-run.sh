#!/bin/sh
# Apply FlXtR's karaoke preferences to the portable player and hand over the display.
set -eu
cd "$(dirname "$0")"
app=ultrastardx
[ -x "$app/run.sh" ] || exit 1
mkdir -p "$app/songs"

receiver=
if [ -r /proc/asound/cards ]; then
    receiver=$(awk '/USB-Audio - Wireless Mic #[0-9]+/ {
        card=$1
        sub(/^.*USB-Audio - /, "")
        printf "%s: USB Audio (hw:%d,0)", $0, card
        exit
    }' /proc/asound/cards)
fi
ini=$app/config.ini
touch "$ini"
temp=$(mktemp "$app/.config.ini.XXXXXX")
trap 'rm -f "$temp"' EXIT
awk -v receiver="$receiver" '
    BEGIN {
        channels=0; monitor=0; delay=140; vocals=100
    }
    FILENAME == ARGV[1] {
        split($0, setting, "=")
        value=setting[2]
        if (value !~ /^[0-9]+$/) next
        if (setting[1]=="karaoke_channels" && value<=2) channels=value+0
        if (setting[1]=="karaoke_monitor" && value<=1) monitor=value+0
        if (setting[1]=="karaoke_delay" && value<=500) delay=value+0
        if (setting[1]=="karaoke_vocals" && value<=100) vocals=value+0
        next
    }
    {
        sub(/\r$/, "")
        line[++count]=$0
    }
    END {
        section=""
        next_device=1
        for (i=1; i<=count; i++) {
            field=line[i]
            if (field ~ /^\[/) section=tolower(field)
            key=tolower(field)
            if (section=="[record]" && key ~ /^devicename\[[0-9]+\][ \t]*=/) {
                index_text=key; sub(/^[^[]*\[/,"",index_text); sub(/\].*$/,"",index_text)
                slot=index_text+0
                if (slot>=next_device) next_device=slot+1
                sub(/^[^=]*=[ \t]*/,"",field)
                if (field==receiver) device=slot
            }
        }
        if (!device) device=next_device
        auto_mic=(receiver!="" && channels!=2)
        section=""
        for (i=1; i<=count; i++) {
            field=line[i]
            if (field ~ /^\[/) {
                update(section)
                section=tolower(field)
                seen[section]=1
            }
            key=tolower(field); sub(/=.*/,"",key); sub(/[ \t]+$/,"",key)
            if (section=="[sound]" && (key=="voicepassthrough" || key=="vocalsvolume")) continue
            if (section=="[game]" && key=="micdelay") continue
            if (auto_mic && section=="[record]" &&
                (key=="devicename[" device "]" || key=="channel1[" device "]" || key=="channel2[" device "]")) continue
            print field
        }
        update(section)
        if (!seen["[sound]"]) { print "[Sound]"; update("[sound]") }
        if (!seen["[game]"]) { print "[Game]"; update("[game]") }
        if (auto_mic && !seen["[record]"]) { print "[Record]"; update("[record]") }
    }
    function update(section) {
        if (section=="[sound]") {
            print "VoicePassthrough=" (monitor ? "On" : "Off")
            print "VocalsVolume=" vocals
        }
        if (section=="[game]") print "MicDelay=" delay
        if (auto_mic && section=="[record]") {
            print "DeviceName[" device "]=" receiver
            print "Channel1[" device "]=" (channels ? 2 : 1)
            print "Channel2[" device "]=" (channels ? 1 : 2)
        }
    }
' settings.cfg "$ini" > "$temp"
mv -f "$temp" "$ini"
trap - EXIT
exec "$app/run.sh" -Joypad
