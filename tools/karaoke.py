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
from typing import NamedTuple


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
Style: Guide,{font},20,&H00FFFFFF,&H00FFFFFF,&H00101010,&H80000000,-1,0,0,0,100,100,0,0,1,0,0,7,0,0,0,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
"""


class ChartNote(NamedTuple):
    beat: int
    length: int
    pitch: int
    lyric: str
    kind: str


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
                match = re.fullmatch(r"([:*FfRrGg])\s+(-?\d+)\s+(\d+)\s+(-?\d+)[ \t](.*)", raw.lstrip())
                if match is None or int(match[3]) <= 0:
                    raise ValueError
                note = ChartNote(int(match[2]), int(match[3]), int(match[4]), match[5], match[1])
                for player in players:
                    lines[player].append(note)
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


def pitch_guide_events(player, first, end, notes):
    pitches = [pitch for _, _, pitch in notes]
    if not pitches:
        return []
    left, right = 132, 1168
    top = 32 if player == "P1" else 148
    low, high = min(pitches), max(pitches)
    pitch_span = max(12, high - low)
    middle = (high + low) / 2
    accent = "00DFFF" if player == "P1" else "FFFF64"

    def x_at(tick):
        return left + round((right - left) * (tick - first) / (end - first))

    def event(layer, start, stop, text):
        return f"Dialogue: {layer},{ass_time(start)},{ass_time(stop)},Guide,,0,0,0,,{text}\n"

    def bar(x, y, width, height, color, alpha="00"):
        return (r"{\an7\pos(%d,%d)\1c&H%s&\1a&H%s&\p1}" % (x, y, color, alpha)
                + f"m 0 0 l {width} 0 {width} {height} 0 {height}" + r"{\p0}")

    events = [
        event(0, first, end, bar(64, top, 1120, 104, "201810", "20")),
        event(2, first, end, r"{\an7\pos(80,%d)\1c&H%s&}%s" % (top + 40, accent, player)),
    ]
    for start, stop, pitch in notes:
        x = x_at(start)
        y = top + 46 - round(72 * (pitch - middle) / pitch_span)
        width = max(1, x_at(stop) - x)
        events.append(event(1, first, end, bar(x, y, width, 10, "DED2C5", "30")))
        events.append(event(2, start, stop, bar(x, y, width, 10, accent)))

    cursor = (r"{\an7\move(%d,%d,%d,%d)\1c&HFFFFFF&\1a&H30&\p1}"
              % (left, top + 8, right, top + 8) + r"m 0 0 l 2 0 2 88 0 88{\p0}")
    events.append(event(3, first, end, cursor))
    return events


def chart_ass(path, encoding, font, offset_ms, pitch_guide=False):
    if any(char in font for char in ",\r\n") or not font.strip():
        raise ValueError("Choose a font family without commas or line breaks")
    phrases, bpm, gap = parse_chart(path, path.read_text(encoding=encoding))

    def tick(beat):
        return round((gap + offset_ms) / 10 + beat * 1500 / bpm)

    output = [ASS_HEADER.format(font=font)]
    previous_end = defaultdict(int)
    for player, notes in phrases:
        notes.sort(key=lambda note: note.beat)
        first = max(0, tick(notes[0].beat))
        preview = first
        if pitch_guide:
            preview = min(first, max(first - 150, previous_end[player]))
        end = preview
        parts = []
        pitched_notes = []
        for index, (beat, length, pitch, lyric, kind) in enumerate(notes):
            start = max(end, tick(beat))
            stop = tick(beat + length)
            if index + 1 < len(notes):
                stop = min(stop, tick(notes[index + 1].beat))
            if stop <= start:
                continue
            if start > end:
                parts.append(r"{\k%d}" % (start - end) + "\u200b")
            lyric = lyric.translate(str.maketrans({"\\": "＼", "{": "｛", "}": "｝"}))
            # ASS ignores leading ASCII spaces. Preserve word separators.
            parts.append(r"{\kf%d}" % (stop - start) + lyric.replace(" ", r"\h"))
            if kind in ":*Gg":
                pitched_notes.append((start, stop, pitch))
            end = stop
        if parts:
            output.append(
                f"Dialogue: 0,{ass_time(preview)},{ass_time(end)},{player},,0,0,0,,"
                + "".join(parts) + "\n"
            )
            if pitch_guide:
                output.extend(pitch_guide_events(player, preview, end, pitched_notes))
            previous_end[player] = max(previous_end[player], end)
    if len(output) == 1:
        raise ValueError("The lyric cues end before video playback")
    return "".join(output)


def audio_filters(selection):
    if selection:
        channel = {"left": "FL", "right": "FR"}[selection]
        return ["-af", f"pan=stereo|FL={channel}|FR={channel}"]
    return []


def video_filters(args, source, ffmpeg, staging):
    filters = [VIDEO_SCALE]
    if args.chord_guide:
        from karaoke_chords import write_chords

        if write_chords(source, args.audio_track, ffmpeg, Path(staging) / "chords.srt"):
            # FFmpeg's SRT converter uses SSA's middle-right alignment.
            # Reserve the top and bottom for UltraStar's score and lyrics.
            filters.append("subtitles=chords.srt:force_style='Alignment=11,FontSize=24,MarginR=48,Outline=3'")
        else:
            print("No confident chord cues detected")
    return filters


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
            "-map", "0:v:0", "-an", "-vf", ",".join(video_filters(args, source, ffmpeg, song)),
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


def write_native_guide(args, source, ffmpeg, output):
    phrases, bpm, gap = parse_chart(args.chart, args.chart.read_text(encoding=args.encoding))

    def milliseconds(beat):
        return round(gap + args.offset_ms + beat * 15000 / bpm)

    cues = []
    for _, phrase in phrases:
        notes = sorted(phrase, key=lambda note: note.beat)
        lyric = " ".join("".join(note.lyric for note in notes).split())
        if lyric:
            cues.append((milliseconds(notes[0].beat),
                         max(milliseconds(note.beat + note.length) for note in notes),
                         "L", lyric[:80]))
        for note in notes:
            if note.kind in ":*Gg" and -48 <= note.pitch <= 67:
                cues.append((milliseconds(note.beat), milliseconds(note.beat + note.length),
                             "N", str(note.pitch)))
    if args.chord_guide:
        from karaoke_chords import read_chords

        for start, end, chord in read_chords(source, args.audio_track, ffmpeg):
            cues.append((round(start * 1000), round(end * 1000), "C", chord))
    lines = ["FLXTR-KARAOKE-1\n"]
    for start, end, kind, text in sorted(cues):
        start = max(0, start)
        if start < end <= 3600000:
            lines.append(f"{kind}\t{start}\t{end}\t{text}\n")
    if len(lines) <= 1 or len(lines) > 4097:
        raise ValueError("The FlXtR guide must have between 1 and 4096 timed cues")
    output.write_text("".join(lines), encoding="utf-8")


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
    if args.pitch_guide and (not args.chart or args.ultrastar):
        raise ValueError("--pitch-guide requires --chart and MP4 output")
    guide = destination.with_suffix(".flxguide") if args.native_guide else None
    if guide and (not args.chart or args.ultrastar or args.pitch_guide):
        raise ValueError("--native-guide requires a chart and an MP4 output")
    if guide and (guide.exists() or guide.is_symlink()):
        raise FileExistsError(f"Guide already exists: {guide}")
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
        filters = [VIDEO_SCALE] if guide else video_filters(args, source, ffmpeg, staging)
        if guide:
            write_native_guide(args, source, ffmpeg, Path(staging) / "song.flxguide")
        elif args.chart:
            (Path(staging) / "lyrics.ass").write_text(
                chart_ass(args.chart, args.encoding, args.font, args.offset_ms, args.pitch_guide),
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
        if guide:
            guide.hardlink_to(Path(staging) / "song.flxguide")
        try:
            destination.hardlink_to(Path(staging) / "song.mp4")
        except OSError:
            if guide:
                guide.unlink()
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("video", type=Path, help="Local video downloaded with yt-dlp")
    parser.add_argument("output", type=Path, help="New H.264/AAC MP4 or UltraStar song folder")
    parser.add_argument("--ultrastar", action="store_true", help="Export a native UltraStar Deluxe song folder")
    parser.add_argument("--accompaniment-track", type=int, help="UltraStar accompaniment audio stream index")
    parser.add_argument("--accompaniment-channel", choices=("left", "right"),
                        help="UltraStar accompaniment channel in a split-stereo mix")
    parser.add_argument("--chart", type=Path, help="UltraStar v1 TXT with absolute timing")
    parser.add_argument("--native-guide", action="store_true", help="Export a switchable FlXtR guide beside the MP4")
    parser.add_argument("--pitch-guide", action="store_true", help="Render target vocal notes above the timed lyrics")
    parser.add_argument("--chord-guide", action="store_true", help="Estimate and display chords from the selected audio stream")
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
