#!/usr/bin/env python3
"""Prepare a local karaoke video for FlXtR or a song folder for UltraStar Deluxe."""

import argparse
import os
import re
from collections import defaultdict
from fractions import Fraction
from pathlib import Path
import subprocess
import tempfile


ASS_HEADER = """[Script Info]
ScriptType: v4.00+
PlayResX: 1280
PlayResY: 720
WrapStyle: 2
ScaledBorderAndShadow: yes

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: P1,{font},48,&H0000DFFF,&H00FFFFFF,&H00101010,&H80000000,-1,0,0,0,100,100,0,0,1,3,1,2,48,48,32,1
Style: P2,{font},48,&H00FFFF64,&H00FFFFFF,&H00101010,&H80000000,-1,0,0,0,100,100,0,0,1,3,1,2,48,48,92,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
"""


def parse_chart(path, source):
    headers = {}
    phrases = []
    lines = defaultdict(list)
    players = ("P1",)

    def finish():
        for player, notes in lines.items():
            if notes:
                phrases.append((player, notes[:]))
                notes.clear()

    for number, raw in enumerate(source.splitlines(), 1):
        line = raw.strip()
        if line.startswith("#"):
            tag, sep, value = line[1:].partition(":")
            if sep:
                headers[tag.upper()] = value.strip()
        elif line in ("P1", "P2", "P3"):
            finish()
            players = ("P1", "P2") if line == "P3" else (line,)
        elif line == "E":
            break
        elif line.startswith("- "):
            for player in players:
                if lines[player]:
                    phrases.append((player, lines[player][:]))
                    lines[player].clear()
        elif line and line[0] in ":*FfRrGg":
            try:
                # Consume one separator after the pitch and preserve lyric spaces.
                match = re.fullmatch(r"[:*FfRrGg]\s+(-?\d+)\s+(\d+)\s+-?\d+[ \t](.*)", raw.lstrip())
                if match is None or int(match[2]) <= 0:
                    raise ValueError
                for player in players:
                    lines[player].append((int(match[1]), int(match[2]), match[3]))
            except ValueError as error:
                raise ValueError(f"{path}:{number}: invalid UltraStar note") from error
    finish()

    if headers.get("RELATIVE", "").lower() == "yes":
        raise ValueError("Use an absolute-timing UltraStar chart")
    if headers.get("VERSION", "1").split(".")[0] != "1":
        raise ValueError("Use an UltraStar v1 chart")
    bpm = Fraction(headers.get("BPM", "0").replace(",", "."))
    if bpm <= 0 or not phrases:
        raise ValueError("The UltraStar chart needs a positive BPM and lyric notes")
    return phrases, bpm, Fraction(headers.get("GAP", "0").replace(",", "."))


def ass_time(ticks):
    seconds, cs = divmod(ticks, 100)
    minutes, sec = divmod(seconds, 60)
    hours, minute = divmod(minutes, 60)
    return f"{hours}:{minute:02}:{sec:02}.{cs:02}"


def chart_ass(path, encoding, font, offset_ms):
    if any(char in font for char in ",\r\n") or not font.strip():
        raise ValueError("Choose a font family without commas or line breaks")
    phrases, bpm, gap = parse_chart(path, path.read_text(encoding=encoding))

    def tick(beat):
        return round((gap + offset_ms) / 10 + beat * 1500 / bpm)

    output = [ASS_HEADER.format(font=font)]
    for player, notes in phrases:
        notes.sort(key=lambda note: note[0])
        first = max(0, tick(notes[0][0]))
        end = first
        parts = []
        for index, (beat, length, lyric) in enumerate(notes):
            start = max(end, tick(beat))
            stop = tick(beat + length)
            if index + 1 < len(notes):
                stop = min(stop, tick(notes[index + 1][0]))
            if stop <= start:
                continue
            if start > end:
                parts.append(r"{\k%d}" % (start - end) + "\u200b")
            lyric = lyric.translate(str.maketrans({"\\": "＼", "{": "｛", "}": "｝"}))
            # ASS ignores leading ASCII spaces. Preserve word separators.
            parts.append(r"{\kf%d}" % (stop - start) + lyric.replace(" ", r"\h"))
            end = stop
        if parts:
            output.append(
                f"Dialogue: 0,{ass_time(first)},{ass_time(end)},{player},,0,0,0,,"
                + "".join(parts) + "\n"
            )
    if len(output) == 1:
        raise ValueError("The lyric cues end before video playback")
    return "".join(output)


def audio_filters(selection):
    if selection:
        channel = {"left": "FL", "right": "FR"}[selection]
        return ["-af", f"pan=stereo|FL={channel}|FR={channel}"]
    return []


def export_ultrastar(args, source, destination, ffmpeg):
    if not args.chart:
        raise ValueError("--ultrastar requires an UltraStar chart for the song")
    chart = args.chart.read_text(encoding=args.encoding)
    _, _, gap = parse_chart(args.chart, chart)
    metadata = {"TITLE", "ARTIST", "GENRE", "YEAR", "LANGUAGE", "EDITION",
                "CREATOR", "BPM", "VIDEOGAP", "DUETSINGERP1", "DUETSINGERP2"}
    headers, body = [], []
    for raw in chart.splitlines():
        line = raw.strip()
        if line.startswith("#"):
            tag, _, value = line[1:].partition(":")
            if tag.upper() in metadata and value.strip():
                headers.append(f"#{tag.upper()}:{value.strip()}")
        elif line:
            body.append(raw)
            if line == "E":
                break
    tags = {header.split(":", 1)[0] for header in headers}
    if not {"#TITLE", "#ARTIST"} <= tags:
        raise ValueError("The UltraStar chart needs TITLE and ARTIST headers")
    headers.extend([
        "#VERSION:1.1.0", "#AUDIO:audio.mp3", "#VIDEO:video.mp4",
        f"#GAP:{float(gap + args.offset_ms):.6f}".rstrip("0").rstrip("."),
    ])
    has_accompaniment = args.accompaniment_track is not None or args.accompaniment_channel
    if has_accompaniment:
        headers.append("#INSTRUMENTAL:instrumental.mp3")
    if not body or body[-1].strip() != "E":
        body.append("E")

    # Publish the finished folder in one rename on the destination filesystem.
    with tempfile.TemporaryDirectory(prefix=".ultrastar-", dir=destination.parent) as staging:
        song = Path(staging) / "song"
        song.mkdir()
        media = [ffmpeg, "-nostdin", "-i", str(source)]
        subprocess.run(media + [
            "-map", "0:v:0", "-an", "-vf", VIDEO_SCALE,
            "-c:v", "libx264", "-preset", "fast", "-crf", "19", "-pix_fmt", "yuv420p",
            "-movflags", "+faststart", "video.mp4",
        ], cwd=song, check=True)
        mp3 = ["-vn", "-c:a", "libmp3lame", "-q:a", "2", "-ac", "2"]
        subprocess.run(media + [
            "-map", f"0:a:{args.audio_track}", *audio_filters(args.audio_channel), *mp3, "audio.mp3",
        ], cwd=song, check=True)
        if has_accompaniment:
            track = args.accompaniment_track if args.accompaniment_track is not None else args.audio_track
            subprocess.run(media + [
                "-map", f"0:a:{track}", *audio_filters(args.accompaniment_channel),
                *mp3, "instrumental.mp3",
            ], cwd=song, check=True)
        (song / "song.txt").write_text("\n".join(headers + body) + "\n", encoding="utf-8")
        # Reserve the destination so simultaneous exports cannot replace it.
        destination.mkdir()
        try:
            song.rename(destination)
        except OSError:
            destination.rmdir()
            raise


VIDEO_SCALE = (
    "scale=w='min(1280,iw)':h='min(720,ih)':"
    "force_original_aspect_ratio=decrease:force_divisible_by=2"
)


def prepare(args):
    source = args.video.resolve()
    destination = args.output.parent.resolve() / args.output.name
    if not source.is_file():
        raise ValueError(f"Video file does not exist: {source}")
    if destination.exists() or destination.is_symlink():
        raise FileExistsError(f"Output already exists: {destination}")
    if args.audio_track < 0:
        raise ValueError("Audio track index must be zero or greater")
    if args.accompaniment_track is not None and args.accompaniment_track < 0:
        raise ValueError("Accompaniment track index must be zero or greater")
    ffmpeg = str(Path(args.ffmpeg).resolve()) if os.sep in args.ffmpeg else args.ffmpeg
    if args.ultrastar:
        export_ultrastar(args, source, destination, ffmpeg)
        return
    if args.accompaniment_track is not None or args.accompaniment_channel:
        raise ValueError("Separate accompaniment requires --ultrastar")
    if destination.suffix.lower() != ".mp4":
        raise ValueError("Output must use the .mp4 extension")

    # Fixed ASS basename avoids the multiple levels of FFmpeg filter escaping.
    with tempfile.TemporaryDirectory(prefix=".karaoke-", dir=destination.parent) as staging:
        command = [ffmpeg, "-nostdin", "-i", str(source)]
        filters = [VIDEO_SCALE]
        if args.chart:
            (Path(staging) / "lyrics.ass").write_text(
                chart_ass(args.chart, args.encoding, args.font, args.offset_ms),
                encoding="utf-8",
            )
            filters.append("ass=lyrics.ass")
        command.extend([
            "-map", "0:v:0", "-map", f"0:a:{args.audio_track}",
            "-vf", ",".join(filters),
            "-c:v", "libx264", "-preset", "fast", "-crf", "19", "-pix_fmt", "yuv420p",
            "-c:a", "aac", "-b:a", "192k", "-ac", "2",
        ])
        command.extend(audio_filters(args.audio_channel))
        command.extend(["-movflags", "+faststart", "song.mp4"])
        subprocess.run(command, cwd=staging, check=True)
        # Publish atomically and fail if another import created the destination.
        destination.hardlink_to(Path(staging) / "song.mp4")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("video", type=Path, help="Local video downloaded with yt-dlp")
    parser.add_argument("output", type=Path, help="New H.264/AAC MP4 or UltraStar song folder")
    parser.add_argument("--ultrastar", action="store_true", help="Export a native UltraStar Deluxe song folder")
    parser.add_argument("--accompaniment-track", type=int, help="UltraStar accompaniment audio stream index")
    parser.add_argument("--accompaniment-channel", choices=("left", "right"),
                        help="UltraStar accompaniment channel in a split-stereo mix")
    parser.add_argument("--chart", type=Path, help="UltraStar v1 TXT with absolute timing")
    parser.add_argument("--encoding", default="utf-8-sig", help="Chart encoding, e.g. gb18030 or big5")
    parser.add_argument("--font", default="Noto Sans CJK SC", help="Installed ASS font family")
    parser.add_argument("--offset-ms", type=int, default=0, help="Additional lyric delay in milliseconds")
    parser.add_argument("--audio-track", type=int, default=0, help="Zero-based audio stream index")
    parser.add_argument("--audio-channel", choices=("left", "right"), help="Use a split-stereo channel")
    parser.add_argument("--ffmpeg", default="ffmpeg", help="FFmpeg executable or absolute path")
    args = parser.parse_args()
    try:
        prepare(args)
    except (OSError, ValueError, LookupError, ZeroDivisionError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"karaoke: {error}\n")


if __name__ == "__main__":
    main()
