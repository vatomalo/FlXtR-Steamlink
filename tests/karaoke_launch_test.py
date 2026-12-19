"""Exercise the Steam Link handoff with a stand-in UltraStar executable."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile


PACKAGE = Path(__file__).resolve().parents[1] / "packaging"


def executable(path, source):
    path.write_text(source)
    path.chmod(0o755)


with tempfile.TemporaryDirectory(prefix="karaoke fixture ") as directory:
    app = Path(directory)
    player = app / "ultrastardx"
    player.mkdir()
    tools = app / "bin"
    tools.mkdir()
    for script in ("greenlink.sh", "karaoke-run.sh"):
        shutil.copy(PACKAGE / script, app)

    executable(app / "greenlink", """#!/bin/sh
set -eu
test "$FLXTR_ULTRASTAR_HANDOFF" = 1
if [ "$#" -eq 0 ]; then exit 49; fi
test "$#" -eq 2
test "$1" = --settings-tab
test "$2" = KARAOKE
test ! -e handoff/busy
test "$(cat karaoke-exit-status)" = "$KARAOKE_TEST_EXIT"
touch returned
""")
    executable(player / "run.sh", """#!/bin/sh
set -eu
test -f handoff/busy
printf '%s\\n' "$@" > player-args
echo 'UltraStar log fixture'
exit "$KARAOKE_TEST_EXIT"
""")
    executable(tools / "awk", """#!/bin/sh
if [ "$#" -eq 2 ] && [ "$2" = /proc/asound/cards ]; then
    set -- "$1" "$KARAOKE_TEST_CARDS"
fi
exec "$KARAOKE_TEST_AWK" "$@"
""")

    fixture_cards = app / "cards"
    fixture_cards.write_text(" 2 [Mic123 ]: USB-Audio - Wireless Mic #123\n")
    config = player / "config.ini"
    sound_options = "[Sound]\nVoicePassthrough=On\nVocalsVolume=35\n[Game]\nMicDelay=210\n"
    other_device = "[Record]\nDeviceName[1]=USB input\nChannel1[1]=3\n"
    config.write_text(sound_options + other_device)
    env = dict(
        os.environ,
        FLXTR_SKIP_UPDATE="1",
        PATH=f"{tools}:{os.environ['PATH']}",
        KARAOKE_TEST_AWK=shutil.which("awk"),
        KARAOKE_TEST_CARDS=str(fixture_cards),
    )

    def launch(exit_status):
        finished = subprocess.run(
            ["sh", "greenlink.sh"], cwd=app,
            env=dict(env, KARAOKE_TEST_EXIT=str(exit_status)),
            capture_output=True, text=True, timeout=10,
        )
        assert finished.returncode == 0, finished.stdout + finished.stderr
        (app / "returned").unlink()
        assert (app / "player-args").read_text().splitlines() == [
            "-Joypad", "-ConfigFile", str(config), "-SongPath", str(player / "songs"),
        ]
        assert (player / "songs").is_dir()
        assert (app / "karaoke.log").read_text() == "UltraStar log fixture\n"
        assert not list(player.glob(".config.ini.*"))

    launch(0)
    receiver = "DeviceName[2]=Wireless Mic #123: USB Audio (hw:2,0)\n"
    assert config.read_text() == sound_options + other_device + receiver + "Channel1[2]=1\nChannel2[2]=2\n"

    # An existing manual channel assignment survives reconnecting at another ALSA slot.
    assigned_channels = "Channel1[2]=2\nChannel2[2]=1\n"
    config.write_text(sound_options + other_device + receiver + assigned_channels)
    fixture_cards.write_text(" 3 [Mic123 ]: USB-Audio - Wireless Mic #123\n")
    launch(7)
    assert config.read_text() == sound_options + other_device + receiver.replace("hw:2", "hw:3") + assigned_channels

    # The FlXtR microphone setting decides whether UltraStar plays the voices.
    settings = app / "settings.cfg"
    for level, expected in ((0, "Off"), (100, "On")):
        settings.write_text(f"karaoke_features=0\nkaraoke_mic={level}\n")
        launch(0)
        assert config.read_text().count("VoicePassthrough=") == 1
        assert f"VoicePassthrough={expected}\n[Game]" in config.read_text()
    config.write_text(other_device + receiver + assigned_channels)
    launch(0)
    assert "[Sound]\nVoicePassthrough=On\n" in config.read_text()
    assert config.read_text().count("[Record]") == 1

    # A launch without a receiver also preserves the UltraStar settings.
    fixture_cards.write_text("")
    previous = config.read_bytes()
    launch(0)
    assert config.read_bytes() == previous

print("PASS: UltraStar launch, song library, SingStar assignment, settings and return to Karaoke")
