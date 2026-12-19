#!/usr/bin/env python3
"""SkyLoft service: sing guides (pitch bars, lyrics, chords) for YouTube karaoke videos.

Karaoke videos have no vocals, so the notes come from elsewhere:
1. a community UltraStar chart for the song (USDB, needs a free account), or
2. the original sung recording: Demucs separates the vocals, Whisper times the
   words and the pitch tracker estimates one note per word.
Either is lined up with the karaoke video by comparing harmony (chroma) over
time, then written as a FlXtR guide the Steam Link player draws.

GET /guide/<video id>?title=<video title>
    200  the guide (FLXTR-KARAOKE-1 text)
    202  queued or working; ask again
    404  no guide could be made (JSON reason), with shorter retries after download failures
    Optional language=zh adds Mandarin pinyin to Hanzi cues, including cached guides.
GET /ultrastar/<video id>?title=<video title>
    200  an UltraStar song archive with a chart aligned to the karaoke video
    202  queued or working
    404  the export failed or the title is missing
"""

import argparse
from collections import Counter
from http.cookiejar import CookieJar
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import html
from itertools import count
import json
import math
from pathlib import Path
import queue
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parent))
from karaoke import parse_chart  # noqa: E402

VIDEO_ID = re.compile(r"[A-Za-z0-9_-]{11}")
EAST_ASIAN_KARAOKE = r"(?:卡拉\s*[oｏ][kｋ]版?|[纯純]?伴奏(?:版|[带帶])?|カラオケ|오프보컬|노래방)"
NOISE = re.compile(
    r"\b(?:karaoke|instrumental|off ?vocal|backing track|sing ?along|minus ?one|no vocals?|"
    r"with lyrics|lyrics?|lyric video|version|duos?|duet|hd|hq|4k|official|video|audio|"
    r"originally performed by|in the style of|key of [a-g][#b]?|key|mv|pv)\b|" + EAST_ASIAN_KARAOKE,
    re.I)
ORIGINAL_SKIP = re.compile(
    r"\b(?:karaoke|instrumental|off ?vocal|backing|minus ?one|cover|remix|nightcore|sped ?up|"
    r"slowed|8d|reverb|live|piano|guitar|bass boosted|tutorial|reaction|loop|1 hour|extended|"
    r"concert|festival|unplugged|acoustic|montreux)\b|現場|现场|演唱[會会]|音樂會|音乐会|ライブ|라이브|" + EAST_ASIAN_KARAOKE,
    re.I)
RATE = 11025            # analysis sample rate
HOP = 0.1               # chroma frame step, seconds
FAILED_RETRY = 7 * 86400
DOWNLOAD_RETRY = 15 * 60
DOWNLOAD_PAUSES = (2, 5, 15)    # seconds before each further yt-dlp attempt
GUIDE_CUE_LIMIT = 4096
GUIDE_TEXT_BYTES = 159
GUIDE_PINYIN_BYTES = 383
CANTONESE = re.compile(r"\bcantonese\b|[粤粵]語|粤语|廣東話|广东话", re.I)


def log(*parts):
    print(time.strftime("%H:%M:%S"), *parts, file=sys.stderr, flush=True)


# ---------------------------------------------------------------- song names

def song_from_title(title):
    """'Bonnie Tyler - Total Eclipse of the Heart (Karaoke With Lyrics)' ->
    ('Bonnie Tyler', 'Total Eclipse of the Heart')."""
    text = html.unescape(title)
    brackets = re.compile(r"[\(\[\{（【]([^\)\]\}）】]*)[\)\]\}）】]")
    # Start with the title outside the upload tags. Some videos put the
    # translated artist and song in parentheses after a generic MV label.
    names = title_names(brackets.sub(" ", text))
    if names[1]:
        return names
    fallback = ("", "")
    for match in brackets.finditer(text):
        names = title_names(match[1])
        if names[0] and names[1]:
            return names
        if not fallback[1] and any(char.isalpha() for char in names[1]):
            fallback = names
    return fallback


def title_names(text):
    parts = [p.strip() for p in re.split(r"\s+[-–—－|:~]\s+|\s*[|｜]\s*", text) if p.strip()]
    cleaned = []
    for part in parts:
        words = NOISE.sub(" ", part)
        words = re.sub(r"\s+", " ", words).strip(" -–—|:,.")
        if words:
            cleaned.append(words)
    if not cleaned:
        return "", ""
    if len(cleaned) == 1:
        return "", cleaned[0]
    return cleaned[0], cleaned[1]


def normal(text):
    text = unicodedata.normalize("NFKC", text).casefold()
    return re.sub(r"[\W_]+", " ", re.sub(r"['’`]", "", text)).strip()


# ---------------------------------------------------------------- downloads

def run(command, **kwargs):
    log("run", " ".join(str(c) for c in command[:4]), "...")
    return subprocess.run(command, check=True, **kwargs)


def yt_dlp(*arguments, **kwargs):
    """Run yt-dlp, trying again when it fails: YouTube answers some downloads
    with 403 and serves the same video a moment later. Each attempt asks for
    fresh media addresses."""
    command = ["yt-dlp", *arguments]
    for pause in DOWNLOAD_PAUSES:
        try:
            return run(command, **kwargs)
        except subprocess.CalledProcessError as error:
            log(f"yt-dlp failed ({error.returncode}), trying again in {pause}s")
            time.sleep(pause)
    return run(command, **kwargs)


def download_audio(url, folder, stem):
    yt_dlp("--no-playlist", "--quiet", "--no-warnings", "-f", "bestaudio/best",
           "-o", str(folder / (stem + ".%(ext)s")), url, timeout=600)
    files = sorted(folder.glob(stem + ".*"))
    if not files:
        raise RuntimeError("download produced no audio")
    return files[0]


def search_original(artist, song, duration, karaoke_video):
    query = f"{artist} {song}".strip()
    entries, seen = [], set()
    # The plain search often ranks the "Artist - Topic" upload first; the
    # "official audio" search catches label uploads the plain one buries.
    for phrase in (query, query + " official audio"):
        found = yt_dlp("--flat-playlist", "--dump-single-json", "--no-warnings", f"ytsearch10:{phrase}",
                       capture_output=True, text=True, timeout=120).stdout
        for entry in json.loads(found).get("entries") or []:
            if entry.get("id") not in seen:
                seen.add(entry.get("id"))
                entries.append(entry)
    # Uploads put artist and song either way round: both names must appear,
    # in the title or as the channel (YouTube's "Artist - Topic").
    artist_name, song_name = normal(artist), normal(song)
    wanted = set(f"{song_name} {artist_name}".split())
    # East Asian uploads often join the song title and artist without spaces.
    joined_names = set()
    if artist_name and song_name and all(unicodedata.east_asian_width(char) in {"F", "W"}
                                         for char in artist_name + song_name):
        joined_names = {artist_name + song_name, song_name + artist_name}
    best, best_score = None, float("-inf")
    for entry in entries:
        title = entry.get("title") or ""
        length = entry.get("duration") or 0
        ident = entry.get("id") or ""
        if ident == karaoke_video or ORIGINAL_SKIP.search(title) or not VIDEO_ID.fullmatch(ident):
            continue
        if not length or not 0.8 * duration <= length <= 1.25 * duration:
            continue
        name = normal(title + " " + (entry.get("channel") or entry.get("uploader") or ""))
        words = set(name.split())
        score = 0
        if not joined_names & words and len(wanted & words) * 4 < len(wanted) * 3:
            # YouTube's own album uploads can name the artist in another
            # script. The time warp still has to match the recording.
            if "topic" not in words or not song_name or song_name != normal(title):
                continue
            score = -4
        score += 3 if "topic" in name.split() else 0
        score += 2 if "official audio" in name else 0
        score += 1 if artist_name and artist_name in name else 0
        score -= abs(length - duration) / max(1.0, duration)
        if score > best_score:
            best, best_score = entry, score
    if best is None:
        raise RuntimeError(f"no original recording found for '{query}'")
    log("original", best.get("id"), best.get("title"))
    return "https://www.youtube.com/watch?v=" + best["id"]


def decode(path, rate=RATE):
    import numpy as np
    pcm = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", str(path), "-vn", "-ac", "1",
                          "-ar", str(rate), "-f", "s16le", "-"],
                         check=True, capture_output=True, timeout=600).stdout
    return np.frombuffer(pcm, dtype="<i2").astype(np.float32) / 32768.0


# ---------------------------------------------------------------- alignment

def chroma(samples):
    """12-bin chroma every HOP seconds, each frame normalised, bins centred."""
    import numpy as np
    size = 4096
    step = int(RATE * HOP)
    frames = max(0, (len(samples) - size) // step + 1)
    if frames < 50:
        raise RuntimeError("audio is too short to line up")
    window = np.hanning(size).astype(np.float32)
    freqs = np.fft.rfftfreq(size, 1 / RATE)
    usable = (freqs >= 65) & (freqs <= 2000)
    classes = (np.round(12 * np.log2(freqs[usable] / 440.0)) + 9) % 12
    out = np.zeros((frames, 12), dtype=np.float32)
    for start in range(0, frames, 512):
        stop = min(frames, start + 512)
        index = np.arange(start, stop)[:, None] * step + np.arange(size)[None, :]
        spectrum = np.abs(np.fft.rfft(samples[index] * window, axis=1))[:, usable]
        for pitch_class in range(12):
            out[start:stop, pitch_class] = spectrum[:, classes == pitch_class].sum(axis=1)
    out = np.log1p(out * 10)
    out -= out.mean(axis=0, keepdims=True)
    norms = np.linalg.norm(out, axis=1, keepdims=True)
    return out / np.maximum(norms, 1e-6)


def best_lag(a, b, low, high):
    """Lag (frames) where b[t + lag] best matches a[t]; score = mean similarity."""
    import numpy as np
    best, best_score, scores = 0, -2.0, []
    for lag in range(low, high + 1):
        start, stop = max(0, -lag), min(len(a), len(b) - lag)
        if stop - start < 50:
            scores.append(-2.0)
            continue
        score = float(np.mean(np.sum(a[start:stop] * b[start + lag:stop + lag], axis=1)))
        scores.append(score)
        if score > best_score:
            best, best_score = lag, score
    valid = [s for s in scores if s > -2]
    spread = float(np.std(valid)) if valid else 0.0
    peak = (best_score - float(np.median(valid))) / spread if spread > 0 else 0.0
    return best, best_score, peak


def pooled(frames, factor):
    import numpy as np
    count = len(frames) // factor
    out = frames[:count * factor].reshape(count, factor, 12).mean(axis=1)
    return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-6)


def key_shift(source, target):
    """Semitones the karaoke track is transposed from the original (-6..+5)."""
    import numpy as np
    a, b = source.mean(axis=0), target.mean(axis=0)
    scores = [float(np.dot(np.roll(a, shift), b)) for shift in range(12)]
    shift = int(np.argmax(scores))
    return shift - 12 if shift > 5 else shift


class TimeMap:
    """Original time -> karaoke time along a DTW path; None where the karaoke
    edit leaves that part of the original out."""

    def __init__(self, source_times, target_times, cut, shift):
        self.source, self.target, self.cut, self.shift = source_times, target_times, cut, shift

    def __call__(self, seconds):
        import numpy as np
        index = int(np.searchsorted(self.source, seconds))
        if index <= 0 or index >= len(self.source):
            return None
        if self.cut[index - 1] or self.cut[min(index, len(self.cut) - 1)]:
            return None
        return float(np.interp(seconds, self.source, self.target))


def align(source, target):
    """Try the original key and the key the harmony suggests; keep the
    better time warp."""
    import numpy as np
    guess = key_shift(source, target)
    best, best_error = None, None
    for shift in sorted({0, guess}):
        try:
            mapping = warp(np.roll(source, shift, axis=1), target, shift)
        except RuntimeError as error:
            best_error = error
            continue
        if best is None or mapping.similarity > best.similarity + 0.02:
            best = mapping
    if best is None:
        raise best_error
    if best.shift:
        log(f"karaoke is transposed {best.shift:+d} semitones")
    return best


def warp(source, target, shift):
    """Dynamic time warping on chroma (0.3 s frames). Diagonal steps follow
    the music; a slow-down/speed-up uses the 1:2 and 2:1 steps; original-only
    passages (album intros, cut verses) take penalised vertical steps and are
    marked cut. The karaoke video may start and end anywhere."""
    import numpy as np
    factor = 3
    a, b = pooled(source, factor), pooled(target, factor)
    cost = (1 - a @ b.T).astype(np.float32)
    n, m = cost.shape
    jump = 0.25
    big = np.float32(1e9)
    total = np.full((n, m), big, dtype=np.float32)
    move = np.zeros((n, m), dtype=np.int8)       # 1 diag, 2 slant(1,2), 3 slant(2,1), 4 vertical
    total[0] = cost[0]
    for i in range(1, n):
        options = np.full((4, m), big, dtype=np.float32)
        options[0, 1:] = total[i - 1, :-1] + cost[i, 1:]
        options[1, 2:] = total[i - 1, :-2] + cost[i, 1:-1] + cost[i, 2:]
        if i >= 2:
            options[2, 1:] = total[i - 2, :-1] + cost[i - 1, 1:] + cost[i, 1:]
        options[3] = total[i - 1] + cost[i] + jump
        choice = np.argmin(options, axis=0)
        total[i] = options[choice, np.arange(m)]
        move[i] = choice + 1
    j = int(np.argmin(total[n - 1]))
    i = n - 1
    path = []
    while i > 0:
        path.append((i, j))
        step = move[i, j]
        if step == 1:
            i, j = i - 1, j - 1
        elif step == 2:
            path.append((i, j - 1))
            i, j = i - 1, j - 2
        elif step == 3:
            path.append((i - 1, j))
            i, j = i - 2, j - 1
        else:
            i -= 1
        if j < 0:
            break
    path.append((max(i, 0), max(j, 0)))
    path.reverse()
    frame = HOP * factor
    rows = np.array([p[0] for p in path])
    cols = np.array([p[1] for p in path])
    # One karaoke time per original frame; a run where the karaoke stands
    # still for over two seconds is a passage the edit does not have.
    source_times, target_times, cut = [], [], []
    run_start = 0
    for k in range(len(rows)):
        if k and cols[k] != cols[k - 1]:
            run_start = k
        stalled = (rows[k] - rows[run_start]) * frame > 2.0
        if source_times and rows[k] * frame == source_times[-1]:
            target_times[-1], cut[-1] = cols[k] * frame, cut[-1] or stalled
            continue
        source_times.append(rows[k] * frame)
        target_times.append(cols[k] * frame)
        cut.append(stalled)
    matched = float(np.mean([1 - cost[r, c] for r, c in path]))
    kept = 1 - sum(cut) / max(1, len(cut))
    log(f"time warp {shift:+d}: similarity {matched:.3f}, {kept:.0%} of the original used")
    if matched < 0.35 or kept < 0.4:
        raise RuntimeError("the karaoke video does not match the original recording")
    mapping = TimeMap(np.array(source_times), np.array(target_times), cut, shift)
    mapping.similarity = matched
    return mapping


# ---------------------------------------------------------------- vocals and notes

def separate_vocals(original, folder):
    # Four jobs of six threads fit the service's 24 CPUs; more threads than
    # CPUs made separation four times slower.
    import os
    env = dict(os.environ, OMP_NUM_THREADS="6", MKL_NUM_THREADS="6")
    run([sys.executable, "-m", "demucs", "--two-stems", "vocals", "-n", "htdemucs", "-j", "4",
         "-o", str(folder / "stems"), str(original)], timeout=1800, env=env,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    vocals = list((folder / "stems").rglob("vocals.wav"))
    if not vocals:
        raise RuntimeError("vocal separation failed")
    return vocals[0]


class PitchTrack:
    """YIN fundamental frequency every 10 ms on separated vocals (16 kHz)."""
    RATE, STEP, SIZE = 16000, 160, 1024
    LOW, HIGH = 16, 200          # lags: 1000 Hz .. 80 Hz

    def __init__(self, samples):
        import numpy as np
        count = max(0, (len(samples) - self.SIZE) // self.STEP)
        self.midi = np.full(count, np.nan, dtype=np.float32)
        half = self.SIZE // 2
        for start in range(0, count, 256):
            stop = min(count, start + 256)
            index = np.arange(start, stop)[:, None] * self.STEP + np.arange(self.SIZE)[None, :]
            frames = samples[index].astype(np.float64)
            loud = np.sqrt(np.mean(frames ** 2, axis=1)) > 0.01
            # sum over j < half of x[j] * x[j + lag], for every lag < half
            whole = np.fft.rfft(frames, n=2 * self.SIZE, axis=1)
            first = np.fft.rfft(frames[:, :half], n=2 * self.SIZE, axis=1)
            corr = np.fft.irfft(np.conj(first) * whole, axis=1)[:, :half]
            energy = np.cumsum(frames ** 2, axis=1)
            head = energy[:, half - 1:half]
            tail = energy[:, half - 1 + np.arange(half)] - energy[:, np.arange(half)] + frames[:, :half] ** 2
            diff = head + tail - 2 * corr
            diff[:, 0] = 0
            cumulative = np.cumsum(diff[:, 1:], axis=1)
            cmnd = np.ones_like(diff)
            cmnd[:, 1:] = diff[:, 1:] * np.arange(1, half) / np.maximum(cumulative, 1e-12)
            for row in range(stop - start):
                if not loud[row]:
                    continue
                curve = cmnd[row]
                below = np.nonzero(curve[self.LOW:self.HIGH] < 0.15)[0]
                if not len(below):
                    continue
                lag = self.LOW + below[0]
                while lag + 1 < self.HIGH and curve[lag + 1] < curve[lag]:
                    lag += 1
                a, b, c = curve[lag - 1], curve[lag], curve[lag + 1]
                bend = (a - c) / (2 * (a + c - 2 * b)) if a + c - 2 * b else 0.0
                frequency = self.RATE / (lag + bend)
                self.midi[start + row] = 69 + 12 * np.log2(frequency / 440.0)

    def word(self, start, end):
        """UltraStar pitch (0 = middle C) of one sung word, or None."""
        import numpy as np
        a, b = int(start * self.RATE / self.STEP), int(end * self.RATE / self.STEP)
        values = self.midi[max(0, a):max(0, b)]
        voiced = values[~np.isnan(values)]
        if len(values) < 3 or len(voiced) < max(3, 0.3 * len(values)):
            return None
        middle = float(np.median(voiced))
        if np.mean(np.abs(voiced - middle) <= 1.5) < 0.5:
            return None
        return int(round(middle)) - 60


LINE_PAUSE = 0.9        # a rest this long starts a new lyric line
LINE_LENGTH = 7.0       # seconds before a line without rests is split
WORD_LENGTH = 2.5       # Whisper stretches a word over the music after it


def sung_lines(words):
    """Whisper segments can span a whole verse and the instrumental after it.
    Cut them where the singer rests, and long lines at their longest rest."""
    words = [(start, min(end, start + WORD_LENGTH), text) for start, end, text in words]
    lines = [[words[0]]]
    for word in words[1:]:
        if word[0] - lines[-1][-1][1] >= LINE_PAUSE:
            lines.append([])
        lines[-1].append(word)
    result = []
    while lines:
        line = lines.pop(0)
        if line[-1][1] - line[0][0] > LINE_LENGTH and len(line) > 3:
            middle = (line[0][0] + line[-1][1]) / 2
            # The longest rest; near the middle when there is none.
            cut = max(range(1, len(line)), key=lambda i: (line[i][0] - line[i - 1][1]) -
                      0.15 * abs(line[i][0] - middle))
            lines[:0] = [line[:cut], line[cut:]]
        else:
            result.append(line)
    return result


def generated_chart(vocals, artist, song, model, mandarin, candidates=(), duration=0):
    """Whisper words + one estimated pitch per word, as an UltraStar chart.
    The published words are used instead when the ones heard locate them."""
    from faster_whisper import WhisperModel
    from karaoke_chart import build_chart

    whisper = WhisperModel(model, device="cpu", compute_type="int8", cpu_threads=24)
    # Hand Whisper samples: its own file reader breaks with some PyAV releases.
    speech = decode(vocals, 16000)
    segments, info = whisper.transcribe(speech, language="zh" if mandarin else None,
                                        word_timestamps=True, vad_filter=True, condition_on_previous_text=False)
    phrases = []
    for segment in segments:
        words = [(w.start, w.end, w.word) for w in (segment.words or []) if w.end > w.start]
        if words:
            phrases.extend((line, True) for line in sung_lines(words))
    log(f"whisper: {len(phrases)} phrases, language {info.language}")
    if not phrases:
        raise RuntimeError("no sung words were recognised in the original")
    import karaoke_chart
    track = PitchTrack(speech)
    lines = heard_lyrics(candidates, phrases, track, duration)
    if lines:
        phrases = [(lyric_words(*line), True) for line in lines]
    # build_chart asks word_pitch(samples, start, end) for each word.
    karaoke_chart.word_pitch = lambda _samples, start, end: track.word(start, end)
    chart, scored, freestyle = build_chart(phrases, (), song or "Song", artist or "Unknown")
    log(f"generated chart: {scored} pitched words, {freestyle} freestyle")
    return chart, info.language, "lyrics" if lines else "generated"


# ---------------------------------------------------------------- published lyrics

LRCLIB = "https://lrclib.net/api/search?"
LRC_LINE = re.compile(r"((?:\[\d+:\d+(?:\.\d+)?\])+)(.*)")
LRC_CREDIT = re.compile(r"[:：]|^\W*$")
LYRIC_LEAD = 0.8        # seconds a line is shown before it is sung


def lrclib(**fields):
    request = urllib.request.Request(LRCLIB + urllib.parse.urlencode(fields),
                                     headers={"User-Agent": "karaoke-guides/1.0"})
    for pause in (5, 20, 0):
        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                return json.loads(response.read().decode("utf-8", "replace"))
        except urllib.error.HTTPError as error:
            if error.code not in (429, 503) or not pause:
                raise
            time.sleep(pause)


def proper_names(artist, song):
    """Uploads are named 'Artist - Song' or 'Song - Artist'. Ask which order
    published recordings have, and use their capitals for a SHOUTED title."""
    if not artist or not song:
        return artist, song
    found = []
    for a, b in ((artist, song), (song, artist)):
        for entry in lrclib(artist_name=a, track_name=b):
            names = entry.get("artistName") or "", entry.get("trackName") or ""
            if tuple(map(normal, names)) == (normal(a), normal(b)):
                found.append(((a, b), names))
    if not found:
        return artist, song
    order = Counter(order for order, _ in found).most_common(1)[0][0]
    spelled = Counter(names for key, names in found if key == order and not names[1].isupper()
                      and not names[0].islower()).most_common(1)
    shouted = any(len(name) > 3 and name.isupper() for name in order)
    return spelled[0][0] if shouted and spelled else order


def parse_lrc(text):
    lines = []
    for row in text.splitlines():
        found = LRC_LINE.match(row.strip())
        if not found:
            continue
        words = " ".join(found.group(2).split())
        for minutes, seconds in re.findall(r"\[(\d+):(\d+(?:\.\d+)?)\]", found.group(1)):
            lines.append((int(minutes) * 60 + float(seconds), words))
    return sorted(lines)


def find_lyrics(artist, song, duration):
    """Line-timed lyrics for recordings about as long as the original."""
    entries = lrclib(track_name=song, artist_name=artist)
    wanted, found = normal(song), []
    for entry in entries:
        length = entry.get("duration") or 0
        if not entry.get("syncedLyrics") or abs(length - duration) > 6 or wanted not in normal(entry.get("trackName") or ""):
            continue
        lines = parse_lrc(entry["syncedLyrics"])
        if sum(bool(words) for _, words in lines) >= 8:
            found.append((abs(length - duration), lines))
    found.sort(key=lambda item: item[0])
    return [lines for _, lines in found[:8]]


def place_lyrics(candidates, track, duration):
    """Pick the lyrics whose lines begin where the singer does, allowing for
    a recording that starts a little earlier or later. None when no set fits."""
    import numpy as np
    voiced = ~np.isnan(track.midi)
    total = np.concatenate([[0], np.cumsum(voiced)])
    step = track.STEP / track.RATE

    def share(start, end):
        a = np.clip((start / step).astype(int), 0, len(voiced))
        b = np.clip((end / step).astype(int), 0, len(voiced))
        return (total[b] - total[a]) / np.maximum(1, b - a)

    best, best_score = None, 0.0
    for lines in candidates:
        starts = np.array([start for start, words in lines if words and not LRC_CREDIT.search(words)])
        if len(starts) < 8:
            continue
        for lag in np.arange(-4, 4.01, 0.05):
            at = starts + lag
            score = float(np.mean(share(at + 0.05, at + 0.65) - share(at - 0.45, at - 0.05))) - 0.01 * abs(lag)
            if score > best_score + 0.005:
                best, best_score = (lines, float(lag)), score
    if best is None or best_score < 0.18:
        log(f"published lyrics do not fit the recording (score {best_score:.2f})")
        return None
    lines, lag = best
    log(f"published lyrics: {len(lines)} lines, shift {lag:+.2f}s, score {best_score:.2f}")
    return lay_lines(lines, lag, track, duration)


def lay_lines(lines, lag, track, duration):
    import numpy as np
    voiced = ~np.isnan(track.midi)
    step = track.STEP / track.RATE
    placed = []
    for index, (start, words) in enumerate(lines):
        if not words or LRC_CREDIT.search(words):
            continue
        start = max(0.0, start + lag)
        limit = lines[index + 1][0] + lag if index + 1 < len(lines) else duration
        limit = min(limit, start + 12, duration)
        sung = np.nonzero(voiced[int(start / step):int(limit / step)])[0]
        end = min(limit, start + (sung[-1] + 1) * step + 0.15) if len(sung) else limit
        if end - start >= 0.3:
            placed.append((start, end, words))
    return placed


def sounds(words):
    """(time, sound) for each syllable. Pinyin without tones makes simplified,
    traditional and misheard characters with the same sound equal."""
    from pypinyin import lazy_pinyin
    return [(start, sound.casefold()) for start, _, text in words
            for sound in lazy_pinyin(re.sub(r"\W+", "", text))]


def heard_lag(lines, heard):
    """Share of lines whose words were heard at one common shift, and it."""
    places = {}
    for at in range(len(heard) - 2):
        places.setdefault(tuple(sound for _, sound in heard[at:at + 3]), []).append(heard[at][0])
    offsets = []
    for index, (start, text) in enumerate(lines):
        if not text or LRC_CREDIT.search(text):
            continue
        end = min(lines[index + 1][0], start + 7) if index + 1 < len(lines) else start + 4
        said = sounds(lyric_words(start, max(end, start + 0.5), text))
        if len(said) >= 3:
            offsets.append([time - said[at][0] for at in range(len(said) - 2)
                            for time in places.get(tuple(sound for _, sound in said[at:at + 3]), ())
                            if abs(time - said[at][0]) <= 12])
    best = (0.0, 0.0)
    for lag in (step / 10 for step in range(-100, 101)):
        near = [min(line, key=lambda offset: abs(offset - lag)) for line in offsets if line]
        near = sorted(offset for offset in near if abs(offset - lag) <= 1)
        if len(near) >= 6 and len(near) / len(offsets) > best[0]:
            best = (len(near) / len(offsets), near[len(near) // 2])
    return best


def heard_lyrics(candidates, phrases, track, duration):
    heard = sounds([word for words, _ in phrases for word in words])
    found = [(heard_lag(lines, heard), lines) for lines in candidates]
    if not found:
        return None
    (share, lag), lines = max(found, key=lambda item: item[0][0])
    log(f"published lyrics by ear: {share:.0%} of the lines heard, shift {lag:+.2f}s")
    return lay_lines(lines, lag, track, duration) if share >= 0.4 else None


def lyric_words(start, end, text):
    """Spread a line's syllables over the time it is sung."""
    parts = re.findall(r"[\u3400-\u9fff\uf900-\ufaff\u3040-\u30ff\uac00-\ud7af]\W*|[^\W\u3400-\u9fff\uf900-\ufaff\u3040-\u30ff\uac00-\ud7af]+\W*", text)
    if not parts:
        return []
    weights = [1 + 0.15 * max(0, len(part.strip()) - 1) for part in parts]
    scale, at, words = (end - start) / sum(weights), start, []
    for part, weight in zip(parts, weights):
        words.append((at, at + weight * scale, part))
        at += weight * scale
    return words


def lyrics_chart(vocals, artist, song, duration, candidates):
    import karaoke_chart
    if not candidates:
        log("no published lyrics with timing")
        return None, None
    track = PitchTrack(decode(vocals, 16000))
    lines = place_lyrics(candidates, track, duration)
    if not lines:
        return None, None
    karaoke_chart.word_pitch = lambda _samples, start, end: track.word(start, end)
    chart, scored, freestyle = karaoke_chart.build_chart(
        [(lyric_words(*line), True) for line in lines], (), song, artist or "Unknown")
    log(f"lyrics chart: {scored} pitched words, {freestyle} freestyle")
    text = "".join(words for _, _, words in lines)
    chinese = sum("\u4e00" <= char <= "\u9fff" for char in text)
    kana = sum("\u3040" <= char <= "\u30ff" for char in text)
    return chart, "zh" if chinese > len(text) / 2 and not kana else None


def chart_activity(chart, frames):
    """Pitch-class activity of the chart's notes, frame by frame (chart time)."""
    import numpy as np
    phrases, bpm, gap = parse_chart(Path("chart.txt"), chart)
    out = np.zeros((frames, 12), dtype=np.float32)
    for _, notes in phrases:
        for note in notes:
            if note.kind not in ":*Gg":
                continue
            start = (gap + note.beat * 15000 / bpm) / 1000
            end = (gap + (note.beat + note.length) * 15000 / bpm) / 1000
            a, b = int(start / HOP), int(end / HOP) + 1
            if 0 <= a < frames:
                out[a:min(b, frames), note.pitch % 12] = 1
    out -= out.mean(axis=0, keepdims=True)
    norms = np.linalg.norm(out, axis=1, keepdims=True)
    return out / np.maximum(norms, 1e-6)


# ---------------------------------------------------------------- USDB charts

class Usdb:
    BASE = "https://usdb.animux.de/index.php"

    def __init__(self, user, password):
        self.user, self.password = user, password
        self.opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(CookieJar()))
        self.ready = False

    def post(self, query, fields):
        data = urllib.parse.urlencode(fields).encode()
        request = urllib.request.Request(self.BASE + "?" + query, data=data,
                                         headers={"User-Agent": "Mozilla/5.0 FlXtR karaoke guides"})
        with self.opener.open(request, timeout=30) as response:
            return response.read().decode("utf-8", "replace")

    def login(self):
        if not self.ready:
            page = self.post("link=login", {"user": self.user, "pass": self.password, "login": "Login"})
            if "logout" not in page.lower():
                raise RuntimeError("USDB login failed")
            self.ready = True

    def find(self, artist, song):
        wanted_song, wanted_artist = normal(song), normal(artist)
        if not wanted_song:
            return None
        self.login()
        page = self.post("link=list", {"interpret": artist, "title": song, "limit": "50",
                                       "order": "rating", "ud": "desc"})
        for match in re.finditer(r"<tr[^>]*>(.*?)</tr>", page, re.S | re.I):
            row = match.group(1)
            ident = re.search(r"link=detail&(?:amp;)?id=(\d+)", row)
            cells = [normal(html.unescape(re.sub(r"<[^>]+>", " ", c)))
                     for c in re.findall(r"<td[^>]*>(.*?)</td>", row, re.S | re.I)]
            if ident and wanted_song in cells and (not wanted_artist or wanted_artist in cells):
                return int(ident.group(1))
        return None

    def chart(self, ident):
        self.login()
        page = self.post(f"link=gettxt&id={ident}", {"wd": "1"})
        found = re.search(r"<textarea[^>]*>(.*?)</textarea>", page, re.S | re.I)
        if not found:
            raise RuntimeError("USDB returned no chart text")
        return html.unescape(found.group(1)).replace("\r\n", "\n")


def load_usdb(data):
    config = data / "usdb.json"
    if not config.is_file():
        return None
    values = json.loads(config.read_text())
    if values.get("user") and values.get("password"):
        return Usdb(values["user"], values["password"])
    return None


# ---------------------------------------------------------------- guide

def aligned_phrases(chart, mapping, offset):
    phrases, bpm, gap = parse_chart(Path("chart.txt"), chart)

    def ms(beat):
        moved = mapping((gap + beat * 15000 / bpm) / 1000 + offset)
        return None if moved is None else round(moved * 1000)

    for player, phrase in phrases:
        notes = sorted(phrase, key=lambda note: note.beat)
        times = [(ms(n.beat), ms(n.beat + n.length)) for n in notes]
        if all(start is not None and end is not None for start, end in times):
            yield player, notes, times


def pinyin_text(lyric):
    if not any(unicodedata.name(char, "").startswith(("CJK UNIFIED IDEOGRAPH-", "CJK COMPATIBILITY IDEOGRAPH-"))
               for char in lyric):
        return ""
    from pypinyin import Style, lazy_pinyin

    parts = []
    size = 0
    for token in lazy_pinyin(lyric, style=Style.TONE):
        token = token.strip()
        if not token:
            continue
        size += len(token.encode("utf-8")) + bool(parts)
        if size > GUIDE_PINYIN_BYTES:
            break
        parts.append(token)
    return " ".join(parts)


def guide_with_pinyin(guide):
    """Add synchronized romanization while keeping the original cue text and timing."""
    lines = guide.splitlines(keepends=True)
    if not lines or lines[0].rstrip("\r\n") != "FLXTR-KARAOKE-1" or any(line.startswith("R\t") for line in lines):
        return guide

    remaining = GUIDE_CUE_LIMIT + 1 - len(lines)
    result = []
    for line in lines:
        result.append(line)
        if remaining <= 0 or not line.startswith("L\t"):
            continue
        fields = line.rstrip("\r\n").split("\t", 3)
        if len(fields) == 4 and (pinyin := pinyin_text(fields[3])):
            if not line.endswith("\n"):
                result.append("\n")
            result.append(f"R\t{fields[1]}\t{fields[2]}\t{pinyin}\n")
            remaining -= 1
    return "".join(result)


def write_guide(chart, mapping, offset, chords, output, mandarin=False, lyrics=True):
    cues, shown = [], 0
    for _, notes, times in aligned_phrases(chart, mapping, offset):
        lyric = " ".join("".join(note.lyric for note in notes).split())
        if lyric and lyrics:
            lyric = lyric[:80].encode("utf-8")[:GUIDE_TEXT_BYTES].decode("utf-8", errors="ignore")
            # Show the words a moment early, once the line before is over.
            start, end = times[0][0], max(end for _, end in times)
            cues.append((max(min(shown, start), start - round(LYRIC_LEAD * 1000)), end, "L", lyric))
            shown = end
        for note, (start, end) in zip(notes, times):
            pitch = note.pitch + mapping.shift
            if note.kind in ":*Gg" and -48 <= pitch <= 67 and end > start:
                cues.append((start, end, "N", str(pitch)))
    for start, end, chord in chords:
        cues.append((round(start * 1000), round(end * 1000), "C", chord))
    lines = ["FLXTR-KARAOKE-1\n"]
    for start, end, kind, text in sorted(cues):
        start = max(0, start)
        text = text.replace("\t", " ").replace("\n", " ")
        if start < end <= 3600000 and len(lines) <= GUIDE_CUE_LIMIT:
            lines.append(f"{kind}\t{start}\t{end}\t{text}\n")
    if not any(line.startswith(("N\t", "L\t")) for line in lines):
        raise RuntimeError("the guide has no notes or lyrics")
    guide = "".join(lines)
    temporary = output.with_suffix(".tmp")
    temporary.write_text(guide_with_pinyin(guide) if mandarin else guide, encoding="utf-8")
    temporary.replace(output)


def align_chart(artist, song, chart, mapping, offset, output):
    lines = [f"#TITLE:{song}", f"#ARTIST:{artist or 'Unknown artist'}", "#BPM:1500"]
    for player, notes, times in aligned_phrases(chart, mapping, offset):
        phrase = []
        for note, (start, stop) in zip(notes, times):
            start, stop = max(0, round(start / 10)), round(stop / 10)
            if stop <= start:
                continue
            phrase.append(f"{note.kind.upper()} {start} {stop - start} {note.pitch + mapping.shift} {note.lyric}")
        if phrase:
            lines.extend((player, *phrase, f"- {max(0, round(max(stop for _, stop in times) / 10))}"))
    temporary = output.with_suffix(".tmp")
    temporary.write_text("\n".join(lines + ["E", ""]), encoding="utf-8")
    temporary.replace(output)


def export_song(video, chart_path, folder, output):
    if not any(line.startswith((": ", "* ", "G ")) for line in chart_path.read_text(encoding="utf-8").splitlines()):
        raise RuntimeError("the aligned chart has no scored notes")

    url = "https://www.youtube.com/watch?v=" + video
    yt_dlp("--no-playlist", "--max-filesize", "256M", "-f", "bv[height<=720]+ba/b[height<=720]",
           "--merge-output-format", "mkv", "-o", str(folder / "input.%(ext)s"), url, timeout=600)
    media = next(folder.glob("input.*"), None)
    if media is None:
        raise RuntimeError("download produced no karaoke video")
    package = folder / "song"
    run([sys.executable, str(Path(__file__).with_name("karaoke.py")), str(media), str(package),
         "--ultrastar", "--chart", str(chart_path)], timeout=600)
    with tempfile.NamedTemporaryFile(dir=output.parent, delete=False) as temporary:
        staged = Path(temporary.name)
        try:
            with tarfile.open(fileobj=temporary, mode="w") as archive:
                for name in ("song.txt", "audio.mp3", "video.mp4"):
                    archive.add(package / name, arcname=name)
            temporary.flush()
            staged.replace(output)
        finally:
            staged.unlink(missing_ok=True)


def make_guide(video, title, data, model, mandarin=False):
    from karaoke_chords import read_chords

    started = time.monotonic()
    artist, song = song_from_title(title)
    if not song:
        raise RuntimeError("cannot tell the song from the video title")
    try:
        artist, song = proper_names(artist, song)
    except Exception as error:
        log("names:", error)
    log(f"{video}: artist '{artist}' song '{song}'")
    with tempfile.TemporaryDirectory(prefix="guide-", dir=data / "work") as directory:
        folder = Path(directory)
        karaoke = download_audio("https://www.youtube.com/watch?v=" + video, folder, "karaoke")
        karaoke_samples = decode(karaoke)
        duration = len(karaoke_samples) / RATE
        karaoke_chroma = chroma(karaoke_samples)

        chart, source = None, "generated"
        usdb = load_usdb(data)
        if usdb:
            try:
                ident = usdb.find(artist, song) or (artist and usdb.find(song, artist))
                if ident:
                    chart, source = usdb.chart(ident), f"usdb:{ident}"
                    log(f"USDB chart {ident}")
            except Exception as error:  # a chart is a bonus; fall back
                log("USDB:", error)

        original = download_audio(search_original(artist, song, duration, video), folder, "original")
        original_samples = decode(original)
        mapping = align(chroma(original_samples), karaoke_chroma)
        offset = 0.0
        vocals = separate_vocals(original, folder)
        if chart is not None:
            # Charts are timed to their own MP3: find where its notes sit in the
            # original vocals, then carry that through to the karaoke video.
            vocal_chroma = chroma(decode(vocals))
            activity = chart_activity(chart, len(vocal_chroma) + int(60 / HOP))
            lag, score, peak = best_lag(activity, vocal_chroma, -int(30 / HOP), int(30 / HOP))
            log(f"chart lag {lag * HOP:+.1f}s score {score:.3f} peak {peak:.1f}")
            if peak >= 3:
                offset = lag * HOP
            else:
                log("chart did not match the original; generating instead")
                chart, source = None, "generated"
        language = None
        if chart is None:
            length, candidates = len(original_samples) / RATE, []
            try:
                candidates = find_lyrics(artist, song, length) or (artist and find_lyrics(song, artist, length)) or []
                chart, language = lyrics_chart(vocals, artist, song, length, candidates)
                source = "lyrics"
            except Exception as error:  # fall back to listening
                log("lyrics:", error)
            mandarin = mandarin or (language == "zh" and not CANTONESE.search(title))
        if chart is None:
            chart, language, source = generated_chart(
                vocals, artist, song, model, mandarin, candidates, length)
            mandarin = mandarin or (language == "zh" and not CANTONESE.search(title))
        elif not mandarin:
            mandarin = bool(re.search(r"^#LANGUAGE:[ \t]*(?:mandarin(?: chinese)?|cmn|zh|普通[话話]|[国國][语語])[ \t]*$",
                                      chart, re.IGNORECASE | re.MULTILINE))
        chords = read_chords(karaoke, 0, "ffmpeg")
        align_chart(artist, song, chart, mapping, offset, data / "charts" / f"{video}.txt")
        output = data / "guides" / f"{video}.flxguide"
        # Misheard words are worse than none: the video shows its own lyrics.
        # Chinese keeps them, because the pinyin is made from them.
        write_guide(chart, mapping, offset, chords, output, mandarin, source != "generated" or mandarin)
        (data / "guides" / f"{video}.json").write_text(json.dumps(
            {"title": title, "artist": artist, "song": song, "source": source,
             "transpose": mapping.shift, "made": int(time.time())}))
        log(f"{video}: guide ready ({source}, {time.monotonic() - started:.1f}s)")


# ---------------------------------------------------------------- service

class Service:
    def __init__(self, data, model):
        self.data, self.model = data, model
        for name in ("guides", "charts", "songs", "failed", "work"):
            (data / name).mkdir(parents=True, exist_ok=True)
        for leftover in (data / "work").iterdir():
            shutil.rmtree(leftover, ignore_errors=True)
        # Give interactive lyrics and pitch overlays priority over library
        # imports waiting in the queue. Each mode keeps its own pending state.
        self.jobs = queue.PriorityQueue()
        self.order = count()
        self.pending = set()
        self.current = None
        self.lock = threading.Lock()
        threading.Thread(target=self.worker, daemon=True).start()

    def failure_path(self, video, ultrastar):
        suffix = "-ultrastar" if ultrastar else ""
        return self.data / "failed" / f"{video}{suffix}.json"

    def failed(self, video, ultrastar, title, mandarin=False):
        path = self.failure_path(video, ultrastar)
        if not path.is_file():
            return None
        failure = json.loads(path.read_text())
        reason = failure.get("reason", "")
        retry = failure.get("retry", DOWNLOAD_RETRY if "yt-dlp" in reason else FAILED_RETRY)
        if time.time() - path.stat().st_mtime >= retry:
            return None
        if mandarin and not failure.get("mandarin"):
            return None
        artist, song = song_from_title(title)
        if song:
            previous = tuple(map(normal, song_from_title(failure.get("title", ""))))
            if reason == "cannot tell the song from the video title" or (normal(artist), normal(song)) != previous:
                return None
        return failure

    def request(self, video, title, ultrastar=False, mandarin=False):
        with self.lock:
            key = (video, ultrastar)
            if key in self.pending:
                return "working"
            if not title:
                return "unknown"
            self.pending.add(key)
            self.jobs.put((ultrastar, next(self.order), video, title, mandarin))
        return "queued"

    def prepare(self, video, title, ultrastar, mandarin=False):
        guide = self.data / "guides" / f"{video}.flxguide"
        if not ultrastar:
            if not guide.is_file():
                make_guide(video, title, self.data, self.model, mandarin)
            return

        package = self.data / "songs" / f"{video}.tar"
        if package.is_file():
            return
        chart = self.data / "charts" / f"{video}.txt"
        if not chart.is_file():
            make_guide(video, title, self.data, self.model, mandarin)
        started = time.monotonic()
        with tempfile.TemporaryDirectory(prefix="export-", dir=self.data / "work") as directory:
            export_song(video, chart, Path(directory), package)
        log(f"{video}: UltraStar export ready ({time.monotonic() - started:.1f}s)")

    def worker(self):
        while True:
            ultrastar, _, video, title, mandarin = self.jobs.get()
            self.current = video
            try:
                self.prepare(video, title, ultrastar, mandarin)
            except Exception as error:
                mode = "UltraStar export" if ultrastar else "guide"
                log(f"{video}: no {mode}: {error}")
                command = getattr(error, "cmd", ())
                retry = DOWNLOAD_RETRY if command and command[0] == "yt-dlp" else FAILED_RETRY
                failure = self.failure_path(video, ultrastar)
                temporary = failure.with_suffix(".tmp")
                temporary.write_text(json.dumps({"title": title, "reason": str(error)[:300],
                                                 "when": int(time.time()), "retry": retry,
                                                 "mandarin": mandarin}))
                temporary.replace(failure)
            finally:
                with self.lock:
                    self.pending.discard((video, ultrastar))
                self.current = None
                self.jobs.task_done()


def handler(service):
    class Handler(BaseHTTPRequestHandler):
        def reply(self, code, body, kind="application/json"):
            data = body.encode() if isinstance(body, str) else json.dumps(body).encode()
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def log_message(self, fmt, *args):
            pass

        def do_GET(self):
            url = urllib.parse.urlsplit(self.path)
            if url.path == "/status":
                return self.reply(200, {"working": service.current, "queued": service.jobs.qsize()})
            match = re.fullmatch(r"/(guide|ultrastar)/([A-Za-z0-9_-]{11})", url.path)
            if not match:
                return self.reply(404, {"error": "not found"})
            mode, video = match.groups()
            ultrastar = mode == "ultrastar"
            query = urllib.parse.parse_qs(url.query)
            title = query.get("title", [""])[0][:200]
            mandarin = query.get("language", [""])[0] == "zh"
            guide = service.data / "guides" / f"{video}.flxguide"
            if ultrastar:
                package = service.data / "songs" / f"{video}.tar"
                if package.is_file():
                    with package.open("rb") as source:
                        self.send_response(200)
                        self.send_header("Content-Type", "application/x-tar")
                        self.send_header("Content-Length", str(package.stat().st_size))
                        self.end_headers()
                        shutil.copyfileobj(source, self.wfile)
                    return
            elif guide.is_file():
                text = guide.read_text(encoding="utf-8")
                return self.reply(200, guide_with_pinyin(text) if mandarin else text, "text/plain; charset=utf-8")
            failure = service.failed(video, ultrastar, title, mandarin)
            if failure:
                return self.reply(404, {"status": "failed", "reason": failure.get("reason", "")})
            state = service.request(video, title, ultrastar, mandarin)
            if state == "unknown":
                return self.reply(404, {"status": "unknown", "reason": "pass ?title= to request a guide"})
            return self.reply(202, {"status": state})

    return Handler


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--listen", default="0.0.0.0:43940")
    parser.add_argument("--data", type=Path, default=Path("/data"))
    parser.add_argument("--model", default="small", help="faster-whisper model")
    parser.add_argument("--make", metavar="VIDEO_ID", help="make one guide and exit")
    parser.add_argument("--title", default="", help="video title for --make")
    parser.add_argument("--language", choices=("zh",), help="request Mandarin pinyin for --make")
    args = parser.parse_args()
    if args.make:
        service = Service(args.data, args.model)
        make_guide(args.make, args.title, args.data, args.model, args.language == "zh")
        return
    host, _, port = args.listen.rpartition(":")
    server = ThreadingHTTPServer((host, int(port)), handler(Service(args.data, args.model)))
    log(f"karaoke guides on {args.listen}, data {args.data}")
    server.serve_forever()


if __name__ == "__main__":
    main()
