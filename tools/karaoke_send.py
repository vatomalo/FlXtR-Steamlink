#!/usr/bin/env python3
"""Download a video, make a karaoke video or UltraStar song, and send it to FlXtR on Steam Link."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shlex
import subprocess
import tempfile
import tarfile
from urllib.parse import urlsplit


def download(args, work):
    command = [
        args.yt_dlp, "--ignore-config", "--no-playlist", "--write-info-json",
        "--max-filesize", "256M", "--socket-timeout", "20",
        "--match-filter", "!is_live & duration <=? 1200",
        "-f", "bv*[height<=720]+ba/b[height<=?720]",
        "--merge-output-format", "mkv", "-o", "source.%(ext)s",
        "--", args.url,
    ]
    subprocess.run(command, cwd=work, check=True, timeout=600)
    metadata = json.loads((work / "source.info.json").read_text(encoding="utf-8"))
    videos = [path for path in work.glob("source.*")
              if path.suffix in {".mkv", ".mp4", ".webm", ".mov"}]
    if len(videos) != 1:
        raise ValueError("yt-dlp did not produce one complete video")
    if videos[0].stat().st_size > 256 * 1024 * 1024:
        raise ValueError("The completed video exceeds 256 MiB")
    duration = subprocess.check_output([
        "ffprobe", "-v", "error", "-show_entries", "format=duration",
        "-of", "default=noprint_wrappers=1:nokey=1", str(videos[0]),
    ], text=True, timeout=20)
    if not 0 < float(duration) <= 1200:
        raise ValueError("The completed video must be at most 20 minutes long")
    return videos[0], metadata


def publish(video, target, directory, filename):
    # Stage in the destination filesystem; readers see only the completed MP4.
    remote = """
        set -e
        cd "$1"
        tmp=$(mktemp .karaoke.XXXXXX)
        trap 'rm -f "$tmp"' EXIT HUP INT TERM
        cat > "$tmp"
        test "$(wc -c < "$tmp")" -eq "$3"
        mv -f "$tmp" "$2"
    """
    command = shlex.join(["sh", "-c", remote, "karaoke-send", directory, filename,
                          str(video.stat().st_size)])
    with video.open("rb") as source:
        subprocess.run([
            "ssh", "-F", "/dev/null", "-o", "BatchMode=yes",
            "-o", "StrictHostKeyChecking=yes", "-o", "ConnectTimeout=8",
            "--", target, command,
        ], stdin=source, check=True, timeout=180)


def publish_song(song, target, directory):
    # The chart and media must become visible to UltraStar together.
    remote = """
        set -e
        cd "$1"
        lock=".$2.lock"
        mkdir "$lock"
        trap 'rm -rf "$lock"' EXIT HUP INT TERM
        test ! -e "$2"
        mkdir "$lock/$2"
        tar -xf - -C "$lock/$2"
        test -s "$lock/$2/song.txt"
        test -s "$lock/$2/audio.mp3"
        test -s "$lock/$2/video.mp4"
        mv "$lock/$2" "$2"
    """
    command = shlex.join(["sh", "-c", remote, "karaoke-send", directory, song.name])
    with tempfile.TemporaryFile() as archive:
        with tarfile.open(fileobj=archive, mode="w") as tar:
            for file in sorted(song.iterdir()):
                tar.add(file, arcname=file.name, recursive=False)
        archive.seek(0)
        subprocess.run([
            "ssh", "-F", "/dev/null", "-o", "BatchMode=yes",
            "-o", "StrictHostKeyChecking=yes", "-o", "ConnectTimeout=8",
            "--", target, command,
        ], stdin=archive, check=True, timeout=180)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("url")
    parser.add_argument("--target", required=True, help="SSH login for the Steam Link")
    parser.add_argument("--ultrastar", action="store_true", help="Send a native song to the UltraStar library")
    parser.add_argument("--directory", help="Override the destination directory on Steam Link")
    parser.add_argument("--language", help="Whisper language code")
    parser.add_argument("--model", default="small")
    parser.add_argument("--font", default="Droid Sans Fallback")
    parser.add_argument("--yt-dlp", default="yt-dlp")
    parser.add_argument("--job", default="karaoke-job")
    parser.add_argument("--work-dir", type=Path, help="Parent directory for temporary media files")
    args = parser.parse_args()

    try:
        url = urlsplit(args.url)
        if url.scheme not in {"http", "https"} or not url.hostname:
            raise ValueError("Provide an HTTP or HTTPS video URL")
        with tempfile.TemporaryDirectory(prefix="flxtr-karaoke-send-", dir=args.work_dir) as staging:
            work = Path(staging)
            print("Downloading video on SkyLoft", flush=True)
            source, metadata = download(args, work)
            title = " ".join((metadata.get("track") or metadata.get("title") or "").split()) or "Song"
            artist = " ".join((metadata.get("artist") or metadata.get("uploader") or "").split()) or "Unknown artist"
            identity = metadata.get("webpage_url") or args.url
            key = hashlib.sha256(identity.encode()).hexdigest()[:12]
            slug = re.sub(r"[^a-zA-Z0-9]+", "-", title).strip("-")[:55] or "song"
            basename = f"karaoke-{slug}-{key}"
            filename = basename if args.ultrastar else f"{basename}.mp4"
            output = work / filename
            command = [args.job, str(source), str(output), "--title", title,
                       "--artist", artist, "--model", args.model, "--font", args.font]
            if args.language:
                command.extend(["--language", args.language])
            if args.ultrastar:
                command.append("--ultrastar")
            print("Generating timed lyrics, vocal pitches and chord cues", flush=True)
            subprocess.run(command, check=True)
            if args.ultrastar:
                directory = args.directory or "/home/apps/greenlink/ultrastardx/songs"
                publish_song(output, args.target, directory)
            else:
                directory = args.directory or "/home/apps/greenlink/phone-files"
                publish(output, args.target, directory, filename)
            print(f"Ready on Steam Link at {directory}/{filename}")
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f"karaoke send: {error}\n")


if __name__ == "__main__":
    main()
