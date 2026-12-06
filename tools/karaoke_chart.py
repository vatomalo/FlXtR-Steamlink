#!/usr/bin/env python3
"""Generate a draft UltraStar chart from vocals or timed lyric captions."""

import argparse
from array import array
from html import unescape
import json
import math
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile

from karaoke import parse_chart


PITCH_RATE = 8000
# At 375 BPM one UltraStar tick is exactly 40 ms.
TICKS_PER_SECOND = 25
CUE_TIME = r"(?:\d{1,3}:)?\d{2}:\d{2}[.,]\d{3}"
CUE_ARROW = re.compile(rf"^({CUE_TIME})\s+-->\s+({CUE_TIME})(?:\s|$)")


def cue_seconds(value):
    seconds = 0.0
    for field in value.replace(",", ".").split(":"):
        seconds = seconds * 60 + float(field)
    return seconds


def caption_phrases(path):
    for cue in re.split(r"\n\s*\n", path.read_text(encoding="utf-8-sig")):
        lines = cue.splitlines()
        for index, line in enumerate(lines[:2]):
            match = CUE_ARROW.match(line.strip())
            if match:
                text = " ".join(lines[index + 1:])
                text = unescape(re.sub(r"<[^>]*>", "", text)).strip()
                if text:
                    yield [(cue_seconds(match[1]), cue_seconds(match[2]), text)], False
                break


def transcript_phrases(path):
    data = json.loads(path.read_text(encoding="utf-8-sig"))
    for segment in data["segments"]:
        words = segment.get("words")
        if words is None:
            raise ValueError("Transcript needs Whisper word timestamps")
        if words:
            yield [(float(word["start"]), float(word["end"]), word["word"]) for word in words], True


def detect_pitch(samples, center):
    start = max(0, min(len(samples) - 320, center - 160))
    window = samples[start:start + 320]
    if len(window) < 320 or max(window) - min(window) < 320:
        return None
    # Search the first strong periodic match to avoid choosing a lower harmonic
    # when several integer multiples of the same period are equally plausible.
    differences = [0]
    for lag in range(1, 124):
        differences.append(sum(abs(a - b) for a, b in zip(window[:192], window[lag:lag + 192])))
    cumulative = 0
    normalized = [1.0]
    for lag, difference in enumerate(differences[1:], 1):
        cumulative += difference
        normalized.append(difference * lag / cumulative if cumulative else 1.0)
    for lag in range(8, 123):
        before, current, after = normalized[lag - 1:lag + 2]
        if current < 0.22 and before >= current < after:
            correction = (before - after) / (2 * (before + after - 2 * current))
            return 69 + 12 * math.log2(PITCH_RATE / (lag + correction) / 440) - 60
    return None


def word_pitch(samples, start, end):
    estimates = []
    for fraction in (0.25, 0.5, 0.75):
        center = round((start + (end - start) * fraction) * PITCH_RATE)
        if 0 <= center < len(samples):
            pitch = detect_pitch(samples, center)
            if pitch is not None:
                estimates.append(pitch)
    if len(estimates) >= 2:
        median = statistics.median(estimates)
        if sum(abs(pitch - median) <= 1 for pitch in estimates) >= 2:
            return round(median)
    return None


def build_chart(phrases, samples, title, artist):
    if any(not value.strip() or "\n" in value or "\r" in value for value in (title, artist)):
        raise ValueError("Title and artist must be non-empty single lines")
    output = [f"#TITLE:{title}", f"#ARTIST:{artist}", "#BPM:375", "#GAP:0"]
    previous_end = 0
    scored = freestyle = 0
    for phrase, pitched in phrases:
        notes = []
        for start, end, text in phrase:
            if not (math.isfinite(start) and math.isfinite(end) and end > start >= 0):
                continue
            text = "".join(" " if char.isspace() else char for char in text)
            if not text.strip():
                continue
            begin = max(previous_end, round(start * TICKS_PER_SECOND))
            stop = round(end * TICKS_PER_SECOND)
            if stop <= begin:
                continue
            pitch = word_pitch(samples, begin / TICKS_PER_SECOND, stop / TICKS_PER_SECOND) if pitched else None
            if pitch is None:
                notes.append(f"F {begin} {stop - begin} 0 {text}")
                freestyle += 1
            else:
                notes.append(f": {begin} {stop - begin} {pitch} {text}")
                scored += 1
            previous_end = stop
        if notes:
            output.extend(notes)
            output.append(f"- {previous_end}")
    if not scored and not freestyle:
        raise ValueError("No usable timed lyrics were found")
    # A line break ends a preceding phrase and introduces the next phrase.
    output[-1] = "E"
    return "\n".join(output) + "\n", scored, freestyle


def generate(args):
    if args.captions:
        phrases = caption_phrases(args.captions)
        return build_chart(phrases, (), args.title, args.artist)

    with tempfile.TemporaryDirectory(prefix="flxtr-chart-") as directory:
        work = Path(directory)
        input_args = [args.ffmpeg, "-v", "error", "-nostdin", "-i", str(args.audio),
                      "-map", f"0:a:{args.audio_track}", "-vn", "-ac", "1"]
        pcm = subprocess.check_output(input_args + ["-ar", str(PITCH_RATE), "-f", "s16le", "-"])
        samples = array("h", pcm)
        if sys.byteorder != "little":
            samples.byteswap()
        transcript = args.transcript
        if transcript is None:
            vocal = work / "vocal.wav"
            subprocess.run(input_args + ["-ar", "16000", str(vocal)], check=True)
            command = [args.whisper, str(vocal), "--task", "transcribe", "--model", args.model,
                       "--word_timestamps", "True", "--output_format", "json", "--output_dir", str(work),
                       "--condition_on_previous_text", "False"]
            if args.language:
                command.extend(["--language", args.language])
            subprocess.run(command, check=True)
            transcript = work / "vocal.json"
        chart, scored, freestyle = build_chart(
            transcript_phrases(transcript), samples, args.title, args.artist)
        if not scored:
            raise ValueError("No stable vocal pitches were detected. Use an aligned recording with singing")
        return chart, scored, freestyle


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="New UltraStar TXT file")
    parser.add_argument("--title", required=True)
    parser.add_argument("--artist", required=True)
    parser.add_argument("--audio", type=Path, help="Time-aligned vocals or original mix with singing")
    parser.add_argument("--audio-track", type=int, default=0)
    timing = parser.add_mutually_exclusive_group()
    timing.add_argument("--captions", type=Path, help="SRT or WebVTT lyrics for a freestyle chart")
    timing.add_argument("--transcript", type=Path, help="Existing Whisper JSON with word timestamps")
    parser.add_argument("--language", help="Whisper language code, e.g. zh")
    parser.add_argument("--model", default="small", help="Installed local Whisper model")
    parser.add_argument("--whisper", default="whisper", help="OpenAI Whisper CLI executable")
    parser.add_argument("--ffmpeg", default="ffmpeg", help="FFmpeg executable")
    args = parser.parse_args()
    if not args.captions and not args.audio:
        parser.error("--audio is required for transcription and pitch detection")
    if args.audio_track < 0:
        parser.error("--audio-track must be zero or greater")
    if args.output.exists() or args.output.is_symlink():
        parser.error(f"Output already exists: {args.output}")
    try:
        chart, scored, freestyle = generate(args)
        parse_chart(args.output, chart)
        with args.output.open("x", encoding="utf-8") as output:
            output.write(chart)
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"karaoke chart: {error}\n")
    print(f"{args.output}: {scored} pitched notes, {freestyle} freestyle cues")


if __name__ == "__main__":
    main()
