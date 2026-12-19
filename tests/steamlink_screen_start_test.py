"""The sound starts with the picture, and they stay together after a pause."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading
import time

binary, fixture = (Path(arg).resolve() for arg in sys.argv[1:3])


def play(lead=None, pause=False, env=None):
    with tempfile.TemporaryDirectory() as directory:
        home = Path(directory)
        (home / "phone-files").mkdir()
        (home / "phone-files/video.mp4").write_bytes(fixture.read_bytes())
        if lead:
            (home / "video-decode-lead-ms").write_text(f"{lead}\n")
        reader, writer = os.pipe()
        child = subprocess.Popen(
            [str(binary), "phone-files/video.mp4", "--subtitles", "off", "--control-fd", str(reader)],
            cwd=home, env=dict(os.environ, SDL_AUDIODRIVER="dummy", **(env or {})), pass_fds=(reader,),
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        os.close(reader)
        if pause:
            for delay in (2.5, 1):
                time.sleep(delay)
                os.write(writer, b"P")
        output = child.communicate(timeout=25)[0]
        os.close(writer)
        assert child.returncode == 0, output
        assert "queue is full" not in output and "EMPTY" not in output, output
        return output, [(float(a), int(g)) for a, g in re.findall(r"audio=([\d.]+) .*screen=([+-]\d+)ms", output)]


results = {}
def run(name, **options):
    try:
        results[name] = play(**options)
    except BaseException as error:
        results[name] = error
jobs = [threading.Thread(target=run, args=(name,), kwargs=options) for name, options in {
    "fixed": dict(lead=250), "auto": {}, "mic": dict(env={"FLXTR_KARAOKE_MIC": "100"}),
    "pause": dict(pause=True), "pause mic": dict(pause=True, env={"FLXTR_KARAOKE_MIC": "100"})}.items()]
for job in jobs: job.start()
for job in jobs: job.join()
for name, result in results.items():
    if isinstance(result, BaseException): raise result
    print(name, result[1])
middle = {name: [gap for at, gap in gaps if 1 < at < 7] for name, (_, gaps) in results.items()}
assert min(middle["fixed"]) < -800, middle       # the reported fault
for name in ("auto", "mic"):
    assert "sound started with the picture" in results[name][0]
    # SDL's dummy output plays the microphones' smaller periods too fast, so
    # only the start counts there.
    gaps = middle[name] if name == "auto" else middle[name][:1]
    assert gaps and max(map(abs, gaps)) <= 120, middle
for name in ("pause", "pause mic"):
    late = [gap for at, gap in results[name][1] if 5.5 < at < 7.4]
    assert late and -120 <= min(late) and max(late) <= 320, results[name][1]
print("PASS: the sound starts with the picture and finds it again after a pause")
