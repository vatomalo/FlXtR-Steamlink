#!/bin/sh
cd "$(dirname "$0")" || exit 1
if [ -r assets/moonlight-bootstrap.sh ]; then
    sh assets/moonlight-bootstrap.sh >moonlight-bootstrap.log 2>&1 || true
fi
# Keep the lock through player/game restarts and release it automatically on exit.
# Two SDL sessions can exhaust the Link's small graphics/memory budget.
if command -v flock >/dev/null 2>&1; then
    exec 9>./.session-lock || exit 1
    flock -n 9 || exit 0
fi
# Older updaters copy the complete runtime but only a fixed list of tools.
# Recover newly packaged helpers from that verified runtime on first launch.
mkdir -p tools
for tool in rom_assets state_guard rom_music psp_core som_core; do
    bundled="music-runtime/usr/lib/python3.12/site-packages/$tool.py"
    if [ -f "$bundled" ] && ! cmp -s "$bundled" "tools/$tool.py"; then
        cp "$bundled" "tools/$tool.py.new" && mv -f "tools/$tool.py.new" "tools/$tool.py"
    fi
done

# The box has no reliable clock after some cold boots. Keep HTTPS validation on.
if [ "$(date +%Y)" -lt 2024 ] && command -v ntpd >/dev/null 2>&1; then
    ntpd -n -q -p pool.ntp.org >clock.log 2>&1 &
    clock_pid=$!
    tries=0
    while [ "$tries" -lt 10 ] && [ "$(date +%Y)" -lt 2024 ]; do
        sleep 1
        tries=$((tries + 1))
    done
    kill "$clock_pid" 2>/dev/null || true
    wait "$clock_pid" 2>/dev/null || true
fi
export SDL_GAMECONTROLLERCONFIG="${SDL_GAMECONTROLLERCONFIG:-}"
export FLXTR_ULTRASTAR_HANDOFF=1
if [ "$#" -eq 0 ] && [ -f catalog.local.tsv ]; then
    set -- --catalog catalog.local.tsv
fi
# A failed/offline check must never prevent launch. No credentials on the device.
if [ ! -f .no-auto-update ] && [ "${FLXTR_SKIP_UPDATE:-0}" != 1 ]; then sh ./update.sh >update.log 2>&1 || true; fi
if [ -f samba/.enabled ] && [ -f samba-server.sh ]; then
    sh ./samba-server.sh start >samba-start.log 2>&1 || true
fi
if [ -f tools/state_guard.py ] && [ -f scripts/music-runtime.sh ]; then
    sh scripts/music-runtime.sh tools/state_guard.py seed >state-guard-seed.log 2>&1 &
fi
handoff_pid=
if [ -f tools/handoff.py ]; then
    sh scripts/music-runtime.sh tools/handoff.py serve >handoff.log 2>&1 &
    handoff_pid=$!
fi
tailscale_pid=
if [ -f tools/tailscale_link.py ]; then
    sh scripts/music-runtime.sh tools/tailscale_link.py >/dev/null 2>&1 &
    tailscale_pid=$!
fi
trap '[ -z "$tailscale_pid" ] || { kill "$tailscale_pid" 2>/dev/null; wait "$tailscale_pid" 2>/dev/null; }; [ -z "$handoff_pid" ] || kill "$handoff_pid" 2>/dev/null; rm -f handoff/url.txt handoff/remote-url.txt handoff/armed tailscale/ready' EXIT
if [ -x moonlight/flxtr-audio-test ]; then
    if sh ./moonlight-run.sh list >moonlight/audio-devices.txt.next 2>moonlight/audio-enumeration.log; then
        mv -f moonlight/audio-devices.txt.next moonlight/audio-devices.txt
    else
        rm -f moonlight/audio-devices.txt.next moonlight/audio-devices.txt
    fi
fi
while :; do
    rm -f handoff/busy
    rm -f game-music-request
    ./greenlink "$@" >>greenlink.log 2>&1
    code=$?
    if [ -r ./power-activity.sh ]; then sh ./power-activity.sh --idle >power-activity.log 2>&1 || true; fi
    if [ "$code" -eq 49 ]; then
        mkdir -p handoff; : >handoff/busy
        sh ./karaoke-run.sh >karaoke.log 2>&1 &
        karaoke_pid=$!
        power_guard_pid=
        if [ -r ./power-activity.sh ]; then
            sh ./power-activity.sh "$karaoke_pid" >power-activity.log 2>&1 &
            power_guard_pid=$!
        fi
        wait "$karaoke_pid"
        printf '%d\n' "$?" >karaoke-exit-status
        if [ -n "$power_guard_pid" ]; then
            kill -TERM "$power_guard_pid" 2>/dev/null || true
            wait "$power_guard_pid" 2>/dev/null || true
        fi
        set -- --settings-tab KARAOKE
        continue
    fi
    if [ "$code" -eq 45 ]; then
        mkdir -p moonlight handoff; : >handoff/busy
        sh ./moonlight-run.sh test >moonlight/audio-test.log 2>&1
        printf '%d\n' "$?" >moonlight/audio-test-status.txt
        set -- --settings-tab STREAM
        continue
    fi
    if [ "$code" -eq 44 ]; then
        mkdir -p handoff; : >handoff/busy
        # IDs come directly from the companion's approved catalog.
        game_id=$(cat gamez-request 2>/dev/null) || game_id=
        rm -f gamez-request
        case "$game_id" in
            ''|*[!0-9A-Za-z]*) printf '%s\n' 'Invalid Gamez selection' >moonlight-gamez.log; set -- --library games; continue ;;
        esac
        if [ "${#game_id}" -gt 32 ] || [ ! -f gamez-bridge.conf ]; then
            printf '%s\n' 'Gamez launcher is not configured; refresh the approved catalog' >moonlight-gamez.log
            set -- --library games
            continue
        fi
        bridge_mode=1
        if [ "$bridge_mode" -eq 1 ]; then
            GAMEZ_HOST= GAMEZ_TOKEN_FILE= GAMEZ_SUNSHINE_APP=
            . ./gamez-bridge.conf
            case "$GAMEZ_HOST" in
                ''|*[!0-9A-Za-z.:-]*) printf '%s\n' 'Invalid Gamez bridge host' >moonlight-gamez.log; set -- --library games; continue ;;
            esac
            case "$GAMEZ_SUNSHINE_APP" in
                '') printf '%s\n' 'Missing Sunshine application name' >moonlight-gamez.log; set -- --library games; continue ;;
            esac
            if [ ! -r "$GAMEZ_TOKEN_FILE" ]; then
                printf '%s\n' 'Missing Gamez bridge token' >moonlight-gamez.log
                set -- --library games
                continue
            fi
            token=$(cat "$GAMEZ_TOKEN_FILE")
            # Windows may need longer to hash a large game executable. Once
            # accepted, a retry resumes the same game instead of launching twice.
            if ! curl --fail --silent --show-error --connect-timeout 3 --max-time 120 \
                -X POST -H "Authorization: Bearer $token" \
                --data-binary "$game_id" "http://$GAMEZ_HOST/v1/launch" \
                >gamez-bridge-response.json 2>moonlight-gamez.log; then
                printf '%s\n' 'Gamez companion rejected launch; not starting Moonlight' >>moonlight-gamez.log
                set -- --library games
                continue
            fi
            game=$GAMEZ_SUNSHINE_APP
            ./greenlink-catalog --record-gamez-play "$game_id" >/dev/null 2>&1 || true
        fi
        managed=0
        if [ "$bridge_mode" -eq 1 ] && [ "$game" = 'FlXtR Gamez' ]; then managed=1; fi
        FLXTR_GAMEZ_MANAGED_SESSION=$managed sh ./moonlight-run.sh stream "${GAMEZ_HOST%:*}" "$game" >moonlight-gamez.log 2>&1
        printf '%d\n' "$?" >game-exit-status
        set -- --library games
        continue
    fi
    if [ "$code" -eq 43 ]; then
        mkdir -p handoff; : >handoff/busy
        if [ -f handoff/launch ]; then
            read handoff_id <handoff/launch
            rm -f handoff/launch
            sh scripts/music-runtime.sh tools/handoff.py launch "$handoff_id" >handoff-game.log 2>&1
            set -- --library games
            continue
        fi
        # A broken Steam Link audio/video pipeline can trap RetroArch indefinitely,
        # repeatedly printing MV_PE_InputBufWrite failures and ignoring TERM.
        # Recover ONLY when the same error is actively repeating; normal games
        # have no time limit. The watchdog never touches metadata workers.
        # Keep the previous session even when the user immediately launches again.
        [ ! -f game.previous.log ] || mv -f game.previous.log game.older.log
        [ ! -f game.log ] || mv -f game.log game.previous.log
        rm -f state-session.json
        ./greenlink-catalog --run-game >game.log 2>&1 &
        game_pid=$!
        power_guard_pid=
        if [ -r ./power-activity.sh ]; then
            sh ./power-activity.sh "$game_pid" >power-activity.log 2>&1 &
            power_guard_pid=$!
        fi
        music_guard_pid=
        if [ -f game-music-request ] && [ -f tools/rom_music.py ]; then
            sh scripts/music-runtime.sh tools/rom_music.py "$game_pid" >rom-music.log 2>&1 &
            music_guard_pid=$!
        fi
        state_guard_pid=
        if [ -f tools/state_guard.py ] && [ -f scripts/music-runtime.sh ]; then
            sh scripts/music-runtime.sh tools/state_guard.py watch "$game_pid" >state-guard.log 2>&1 &
            state_guard_pid=$!
        fi
        # Secret of Mana soundtrack bridge (docs/SOM-MUSIC-BRIDGE.md): follows the
        # AI core's song events in game.log, exits by itself for other games
        # and when the game ends. Never alongside a per-ROM background track.
        som_music_pid=
        som_catalog=/home/apps/retroarch/cores/experimental/som_song_names.tsv
        if [ ! -f game-music-request ] && [ -f tools/som_music_bridge.py ] &&
           [ -f scripts/music-runtime.sh ] && [ -r "$som_catalog" ]; then
            nice -n 12 sh scripts/music-runtime.sh tools/som_music_bridge.py --log game.log --from-start \
                --game-pid "$game_pid" --som-wait 60 --catalog "$som_catalog" \
                --mix-control /tmp/flxtr-som-music.play --rate-file /tmp/flxtr-som-audio-rate \
                >som-music.log 2>&1 &
            som_music_pid=$!
        fi
        (
            previous_size=0
            consecutive=0
            while kill -0 "$game_pid" 2>/dev/null; do
                sleep 4
                current_size=$(wc -c <game.log 2>/dev/null) || current_size=0
                # Count only new output: an old error burst followed by healthy
                # logging must not look like a continuing media failure.
                errors=0
                if [ "$current_size" -gt "$previous_size" ]; then
                    errors=$(tail -c "+$((previous_size + 1))" game.log 2>/dev/null | tail -n 64 | grep -c 'MV_PE_InputBufWrite() failed')
                fi
                if [ "$errors" -ge 8 ]; then
                    consecutive=$((consecutive + 1))
                else
                    consecutive=0
                fi
                previous_size=$current_size
                if [ "$consecutive" -ge 3 ]; then
                    printf '%s\n' 'FlXtR watchdog: repeating Steam Link media input failure; recovering RetroArch' >>watchdog.log
                    cp game.log game-failure.log
                    kill -TERM "$game_pid" 2>/dev/null
                    sleep 2
                    kill -KILL "$game_pid" 2>/dev/null
                    break
                fi
            done
        ) &
        watchdog_pid=$!
        wait "$game_pid"
        game_code=$?
        if [ -n "$power_guard_pid" ]; then
            kill -TERM "$power_guard_pid" 2>/dev/null || true
            wait "$power_guard_pid" 2>/dev/null || true
        fi
        if [ -n "$music_guard_pid" ]; then
            kill -TERM "$music_guard_pid" 2>/dev/null
            wait "$music_guard_pid" 2>/dev/null
        fi
        # If the game ended before Python accepted the handoff, release its player.
        if [ -f game-music-request ]; then
            read music_initial music_auto <game-music-request
            case "$music_initial" in
                ''|*[!0-9]*) ;;
                *) if [ "$(cat "/proc/$music_initial/comm" 2>/dev/null)" = greenlink-audio ]; then
                       kill -TERM "$music_initial" 2>/dev/null
                   fi ;;
            esac
            rm -f game-music-request
        fi
        if [ -n "$state_guard_pid" ]; then wait "$state_guard_pid" || true; fi
        if [ -n "$som_music_pid" ]; then wait "$som_music_pid" 2>/dev/null || true; fi
        kill "$watchdog_pid" 2>/dev/null
        wait "$watchdog_pid" 2>/dev/null
        [ "$game_code" -eq 0 ] || cp game.log game-failure.log
        printf '%d\n' "$game_code" >game-exit-status
        set -- --library games
        continue
    fi
    [ "$code" -eq 42 ] || exit "$code"
done
