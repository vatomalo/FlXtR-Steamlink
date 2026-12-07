#!/usr/bin/env python3
"""Automatically generate an UltraStar song folder or a pitch-guided karaoke MP4."""

import argparse
from pathlib import Path
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("video", type=Path)
    parser.add_argument("output", type=Path)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--ultrastar", action="store_true", help="Export an UltraStar song folder")
    modes.add_argument("--native-guide", action="store_true", help="Export an MP4 with a switchable FlXtR guide")
    parser.add_argument("--title", required=True)
    parser.add_argument("--artist", required=True)
    parser.add_argument("--vocals", type=Path, help="Optional time-aligned vocal stem")
    parser.add_argument("--vocal-track", type=int, default=0, help="Audio stream to analyze")
    parser.add_argument("--audio-track", type=int, default=0, help="Audio stream to play")
    parser.add_argument("--language", help="Whisper language code")
    parser.add_argument("--transcript", type=Path, help="Reuse Whisper JSON word timings")
    parser.add_argument("--model", default="small")
    parser.add_argument("--font", default="Noto Sans CJK SC")
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--whisper", default="whisper")
    args = parser.parse_args()
    if not args.video.is_file() or (args.vocals and not args.vocals.is_file()):
        parser.error("The video and any separate vocal input must exist")
    if args.output.exists() or args.output.is_symlink():
        parser.error("Specify a new output path")
    if not args.ultrastar and args.output.suffix.lower() != ".mp4":
        parser.error("Specify a .mp4 output path or use --ultrastar for a song folder")
    if not args.output.parent.is_dir():
        parser.error("The output directory must exist")
    if min(args.audio_track, args.vocal_track) < 0:
        parser.error("Audio stream indexes must be zero or greater")

    scripts = Path(__file__).resolve().parent
    try:
        with tempfile.TemporaryDirectory(prefix="flxtr-karaoke-job-") as work:
            chart = Path(work) / "song.txt"
            command = [
                sys.executable, str(scripts / "karaoke_chart.py"), str(chart),
                "--title", args.title, "--artist", args.artist,
                "--audio", str(args.vocals or args.video), "--audio-track", str(args.vocal_track),
                "--model", args.model, "--ffmpeg", args.ffmpeg, "--whisper", args.whisper,
            ]
            if args.language:
                command.extend(["--language", args.language])
            if args.transcript:
                command.extend(["--transcript", str(args.transcript)])
            subprocess.run(command, check=True)
            mode = "--native-guide" if args.native_guide else "--ultrastar" if args.ultrastar else "--pitch-guide"
            subprocess.run([
                sys.executable, str(scripts / "karaoke.py"), str(args.video), str(args.output),
                "--chart", str(chart), mode,
                "--chord-guide", "--audio-track", str(args.audio_track),
                "--font", args.font, "--ffmpeg", args.ffmpeg,
            ], check=True)
    except subprocess.CalledProcessError as error:
        parser.exit(1, f"karaoke job failed (exit {error.returncode})\n")
    except OSError as error:
        parser.exit(1, f"karaoke job failed: {error}\n")


if __name__ == "__main__":
    main()
