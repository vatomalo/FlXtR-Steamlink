#!/usr/bin/env python3
"""Resolve media and warm a bounded cache for upcoming videos."""
import hashlib
from itertools import islice
import html
from http.client import HTTPException
import json
import os
from pathlib import Path
import re
import random
import ssl
import sys
import shutil
import tempfile
import time
import unicodedata
import urllib.request
from urllib.parse import urlsplit, parse_qs

CACHE = Path('music-cache')
MAX_ROWS = 100
AUDIO_EXTENSIONS = {'.mp3', '.m4a', '.aac', '.flac', '.ogg', '.opus', '.wav'}

def stored_rows(filename, limit=50):
    try:
        rows = []
        for line in (CACHE / filename).read_text(encoding='utf-8').splitlines()[:limit]:
            cells = line.split('\t')
            if len(cells) == 4 and cells[0] in ('video', 'query', 'local'):
                rows.append(tuple(cells))
        return rows
    except OSError:
        return []

def recent_rows():
    return stored_rows('recents.tsv')

def remember(row):
    # A durable, deduplicated history; never persist expiring stream URLs.
    rows = [row] + [old for old in recent_rows() if old[:2] != row[:2]]
    atomic(CACHE / 'recents.tsv', ''.join('\t'.join(cells) + '\n' for cells in rows[:50]))

def library_rows():
    roots = [Path('music'), Path('downloads'), Path('local'), Path.home() / 'Music']
    roots += [Path('/media'), Path('/mnt')]
    rows = stored_rows('saved.tsv', 100)
    rows = [(kind, key, title, artist if artist.startswith('Saved / ') else 'Saved / ' + artist) for kind, key, title, artist in rows]
    if len(rows) >= MAX_ROWS:
        return rows[:MAX_ROWS]
    seen, visited = set(), 0
    saved_keys = {row[1] for row in rows if row[0] == 'local'}
    for root in roots:
        if not root.is_dir():
            continue
        for directory, folders, files in os.walk(root, followlinks=False):
            folders[:] = sorted(f for f in folders if not f.startswith('.'))
            if len(Path(directory).relative_to(root).parts) >= 5:
                folders[:] = []
            visited += 1
            if visited > 2000:
                return rows
            for name in sorted(files):
                path = Path(directory) / name
                if path.suffix.lower() not in AUDIO_EXTENSIONS:
                    continue
                try:
                    key = str(path.resolve())
                    stat = path.stat()
                except OSError:
                    continue
                identity = (stat.st_dev, stat.st_ino)
                if identity in seen or key in saved_keys or len(key.encode('utf-8')) > 220 or any(c in key for c in '\t\r\n'):
                    continue
                seen.add(identity)
                rows.append(('local', key, clean(path.stem), clean('On device / ' + str(path.parent))))
                if len(rows) >= MAX_ROWS:
                    return rows
    return rows

def clean(value, limit=150):
    value = unicodedata.normalize('NFKD', str(value or '')).encode('ascii', 'ignore').decode()
    return re.sub(r'[\x00-\x1f\x7f]', ' ', value)[:limit]

def youtube_title(value, limit):
    title = ' '.join(str(value or '').split())
    title = ''.join(char for char in title if char.isprintable())
    return title.encode('utf-8')[:limit].decode('utf-8', 'ignore')

def spotify_id(value):
    m = re.fullmatch(r'https://open\.spotify\.com/(?:intl-[a-z]+/)?playlist/([A-Za-z0-9]{22})(?:\?[^\s]*)?', value)
    return m.group(1) if m else None

def spotify_rows(document):
    m = re.search(r'<script[^>]+id="__NEXT_DATA__"[^>]*>(.*?)</script>', document, re.S)
    if not m:
        raise ValueError('Spotify did not expose public playlist metadata')
    data = json.loads(html.unescape(m.group(1)))
    entity = data['props']['pageProps']['state']['data']['entity']
    rows = []
    for track in entity.get('trackList', [])[:MAX_ROWS]:
        title, artist = clean(track.get('title')), clean(track.get('subtitle'))
        if title:
            rows.append(('query', clean(f'{artist} {title}', 220), title, artist))
    if not rows:
        raise ValueError('Playlist is private, empty or unavailable; use a public playlist URL')
    return rows

def fetch_spotify(value):
    ident = spotify_id(value)
    if not ident:
        raise ValueError('Use a public open.spotify.com/playlist/ URL')
    context = ssl.create_default_context(cafile=os.environ.get('SSL_CERT_FILE'))
    req = urllib.request.Request(f'https://open.spotify.com/embed/playlist/{ident}', headers={'User-Agent': 'Mozilla/5.0'})
    with urllib.request.urlopen(req, timeout=15, context=context) as response:
        data = response.read(2_000_001)
    if len(data) > 2_000_000:
        raise ValueError('Playlist response too large')
    return spotify_rows(data.decode('utf-8'))

def ydl_options(flat=False):
    options = {'quiet': True, 'no_warnings': True, 'socket_timeout': 15,
               'retries': 1, 'extractor_retries': 1, 'skip_download': True,
               'cachedir': str(CACHE / 'yt-dlp'), 'noplaylist': not flat,
               'extract_flat': 'in_playlist' if flat else False,
               'playlistend': 20, 'format': 'bestaudio[ext=m4a]/bestaudio',
               'js_runtimes': {'quickjs': {'path': str((Path(__file__).resolve().parent.parent / 'music-runtime/bin/qjs.exe') if os.name == 'nt' else Path('scripts/music-qjs.sh').resolve())}}}
    cert = os.environ.get('SSL_CERT_FILE')
    if cert:
        options['cacert'] = cert
    return options

def youtube_address(value):
    parsed = urlsplit(value)
    if parsed.scheme != 'https' or parsed.hostname not in ('youtube.com', 'www.youtube.com', 'music.youtube.com', 'youtu.be'):
        return None
    if parsed.username or parsed.password or parsed.netloc != parsed.hostname:
        return None
    query = parse_qs(parsed.query)
    playlist = query.get('list', [''])[0]
    if playlist and not re.fullmatch(r'[A-Za-z0-9_-]{1,128}', playlist):
        return None
    if parsed.path == '/playlist' and playlist:
        return 'https://www.youtube.com/playlist?list=' + playlist
    if parsed.hostname == 'youtu.be':
        ident = parsed.path[1:]
    elif parsed.path.startswith('/shorts/'):
        ident = parsed.path[len('/shorts/'):]
    elif parsed.path == '/watch':
        ident = query.get('v', [''])[0]
    else:
        return None
    if not re.fullmatch(r'[A-Za-z0-9_-]{11}', ident):
        return None
    return 'https://www.youtube.com/watch?v=' + ident + ('&list=' + playlist if playlist else '')

def search(value):
    if spotify_id(value):
        return fetch_spotify(value)
    if 'spotify.com' in value:
        raise ValueError('Use a public Spotify playlist URL')
    youtube_url = youtube_address(value)
    if value.startswith('https://') and not youtube_url:
        raise ValueError('Use a YouTube video/playlist URL or a public Spotify playlist')
    with youtube_client(True) as ydl:
        data = ydl.extract_info(youtube_url if youtube_url else 'ytsearch20:' + value[:220], download=False)
        if 'entries' in data:
            data['entries'] = list(islice(data['entries'], MAX_ROWS))
    if 'entries' not in data:
        data = {'entries': [data]}
    rows = []
    for entry in data.get('entries', []):
        if entry and re.fullmatch(r'[A-Za-z0-9_-]{11}', entry.get('id', '')):
            rows.append(('video', entry['id'], clean(entry.get('title')), clean(entry.get('channel') or entry.get('uploader'))))
    return rows



def radio_tracks(query):
    """MTV genre station: fresh bounded search, filtered against recent playback.
    Never download whole audio until the native player resolves a selected track.
    """
    if not query.strip():
        raise ValueError('Radio station has no configured MTV genre query')
    # Alternate a few query variants between refills to avoid identical batches.
    variations = ('', ' live performances', ' classics', ' new releases')
    variant = variations[int(time.time() // 180) % len(variations)]
    candidates = search((query[:190] + variant)[:220])
    recent = {row[:2] for row in recent_rows()}
    try:
        history = json.loads((CACHE / 'history.txt').read_text())
        if isinstance(history, list):
            recent.update(('video', key) for key in history[-50:] if isinstance(key, str))
    except (OSError, ValueError):
        pass
    results, seen = [], set()
    for row in candidates:
        if len(row) == 4 and row[:2] not in recent and row[:2] not in seen:
            results.append(row)
            seen.add(row[:2])
    random.shuffle(results)
    if not results:
        raise ValueError('No fresh tracks for this station; tune again')
    return results[:MAX_ROWS]

def discover_current(ident):
    """List neighboring songs from the current YouTube video's radio mix."""
    if ident == 'current':
        try:
            history = json.loads((CACHE / 'history.txt').read_text())
            ident = history[-1] if isinstance(history, list) and history else ''
        except (OSError, ValueError):
            ident = ''
    if not re.fullmatch(r'[A-Za-z0-9_-]{11}', ident or ''):
        raise ValueError('Play a YouTube song before using Current Song discovery')
    with youtube_client(True) as ydl:
        data = ydl.extract_info(
            'https://www.youtube.com/watch?v=' + ident + '&list=RD' + ident,
            download=False)
    recent = {row[:2] for row in recent_rows()}
    recent.add(('video', ident))
    rows = []
    for entry in islice(data.get('entries', []), 80):
        if not entry:
            continue
        key = entry.get('id', '')
        if not re.fullmatch(r'[A-Za-z0-9_-]{11}', key) or ('video', key) in recent:
            continue
        row = ('video', key, clean(entry.get('title')),
               clean(entry.get('channel') or entry.get('uploader')))
        if row[:2] not in {old[:2] for old in rows}:
            rows.append(row)
        if len(rows) >= MAX_ROWS:
            break
    if not rows:
        raise ValueError('No new related songs found; try Weighted Genres')
    return rows

def recommendations():
    """Use YouTube's public radio mix, bounded and without replaying recent IDs."""
    try:
        history = json.loads((CACHE / 'history.txt').read_text())
    except (OSError, ValueError):
        history = []
    if not history or not re.fullmatch(r'[A-Za-z0-9_-]{11}', history[-1]):
        raise ValueError('No current YouTube song for recommendations')
    ident = history[-1]
    with youtube_client(True) as ydl:
        data = ydl.extract_info('https://www.youtube.com/watch?v=' + ident + '&list=RD' + ident, download=False)
        for entry in islice(data.get('entries', []), 20):
            if not entry:
                continue
            key = entry.get('id', '')
            if re.fullmatch(r'[A-Za-z0-9_-]{11}', key) and key not in history:
                resolve('video', key)
                return
    raise ValueError('No new YouTube recommendations available / START to search')

def resolve(kind, value):
    if kind == 'local':
        path = Path(value)
        if not path.is_absolute() or not path.is_file() or path.suffix.lower() not in AUDIO_EXTENSIONS or any(c in value for c in '\t\r\n'):
            raise ValueError('Local audio file is missing or unsupported')
        atomic(CACHE / 'stream.txt', str(path) + '\nMozilla/5.0\n')
        atomic(CACHE / 'playing.txt', clean(path.stem) + '\n')
        remember(('local', str(path), clean(path.stem), 'On device'))
        return
    if kind == 'video' and re.fullmatch(r'[A-Za-z0-9_-]{11}', value):
        query = 'https://www.youtube.com/watch?v=' + value
    elif kind == 'query' and 0 < len(value) <= 220:
        query = 'ytsearch1:' + value
    else:
        raise ValueError('Invalid music selection')
    with youtube_client() as ydl:
        info = ydl.extract_info(query, download=False)
        if 'entries' in info:
            info = next((e for e in info['entries'] if e), None)
        if not info or not info.get('url', '').startswith('https://'):
            raise ValueError('No playable YouTube audio found')
        url = info['url']
        if len(url) > 16000 or '\n' in url or '\r' in url:
            raise ValueError('Invalid audio URL')
        headers = info.get('http_headers', {})
        request = url + '\n' + clean(headers.get('User-Agent', 'Mozilla/5.0'), 500) + '\n'
        atomic(CACHE / 'stream.txt', request)
        atomic(CACHE / 'playing.txt', clean(info.get('title')) + '\n')
        ident = info.get('id', '')
        if re.fullmatch(r'[A-Za-z0-9_-]{11}', ident):
            remember(('video', ident, clean(info.get('title')), clean(info.get('channel') or info.get('uploader'))))
            try:
                history = json.loads((CACHE / 'history.txt').read_text())
                if not isinstance(history, list):
                    history = []
            except (OSError, ValueError):
                history = []
            atomic(CACHE / 'history.txt', json.dumps((history + [ident])[-50:]))

def unplayed_tv_videos(choices):
    """Check only the current candidates while streaming the permanent ledger."""
    remaining = {ident for _, ident in choices}
    try:
        with (CACHE.parent / 'tv-play-history.tsv').open(encoding='utf-8', errors='replace') as history:
            while True:
                line = history.readline(512)
                if not line:
                    break
                if not line.endswith('\n'):
                    while line and not line.endswith('\n'):
                        line = history.readline(512)
                    continue
                fields = line.rstrip('\n').split('\t')
                if (len(fields) == 9 and fields[1:3] == ['started', 'youtube']
                        and fields[7].startswith('youtube:')):
                    remaining.discard(fields[7][8:])
    except OSError:
        pass
    return [choice for choice in choices if choice[1] in remaining]

def tv_video_choices(value, address, history):
    """Cache flat candidate metadata, never expiring signed media URLs."""
    key = hashlib.sha256(value.encode()).hexdigest()
    path = CACHE / ('mtv-candidates-' + key + '.json')
    try:
        failed = json.loads((CACHE / 'video-failures.txt').read_text())
        failed = {key: stamp for key, stamp in failed.items()
                  if isinstance(stamp, (int, float)) and time.time() - stamp < 1800}
    except (OSError, ValueError, AttributeError):
        failed = {}

    def available(entries):
        choices = [('video', e['id']) for e in entries[:20]
                   if isinstance(e, dict) and re.fullmatch(r'[A-Za-z0-9_-]{11}', str(e.get('id', '')))
                   and e['id'] not in history and e['id'] not in failed and not e.get('is_live')
                   and isinstance(e.get('duration', 0), (int, float, type(None)))
                   and (e.get('duration') or 0) <= 1200]
        return unplayed_tv_videos(choices)

    try:
        entries = json.loads(path.read_text()) if time.time() - path.stat().st_mtime < 7200 else []
        choices = available(entries) if isinstance(entries, list) else []
    except (OSError, ValueError):
        choices = []
    if choices:
        print('MTV candidates: cached', len(choices), flush=True)
        return choices
    with youtube_client(True) as ydl:
        data = ydl.extract_info(address or 'ytsearch20:' + value[:220], download=False)
        entries = [dict(id=e.get('id'), duration=e.get('duration'), is_live=e.get('is_live'))
                   for e in islice(data.get('entries', [data]), 20) if isinstance(e, dict)]
    atomic(path, json.dumps(entries))
    for old in sorted(CACHE.glob('mtv-candidates-*.json'), key=lambda p: p.stat().st_mtime, reverse=True)[32:]:
        old.unlink(missing_ok=True)
    choices = available(entries)
    if not choices and history:
        with youtube_client(True) as ydl:
            data = ydl.extract_info('https://www.youtube.com/watch?v=' + history[-1] + '&list=RD' + history[-1], download=False)
            choices = available(list(islice(data.get('entries', []), 20)))
    return choices


VIDEO_CACHE_LIMIT = 256 * 1024 * 1024
VIDEO_ITEM_LIMIT = 64 * 1024 * 1024


def video_cache_key(value, height, muxed):
    return hashlib.sha256(f'v3:{height}:{int(muxed)}:{value}'.encode()).hexdigest()


def video_cache_read(key, allow_links):
    path = CACHE / 'video-media' / (key + '.json')
    try:
        record = json.loads(path.read_text())
        lines = record['lines']
        if not isinstance(lines, list) or len(lines) != 5 or not all(isinstance(v, str) for v in lines):
            return None
        root = path.parent
        expected = [str(root / (key + '.mp4')).replace(os.sep, '/')]
        if lines[2]:
            expected.append(str(root / (key + '.m4a')).replace(os.sep, '/'))
        tracks = [lines[1]] + ([lines[2]] if lines[2] else [])
        if tracks == expected:
            if all((root / Path(track).name).stat().st_size > 0 for track in tracks):
                os.utime(path, None)
                return lines
        elif allow_links and time.time() < record['expires'] and all(t.startswith('https://') for t in tracks):
            return lines
    except (OSError, ValueError, KeyError, TypeError):
        pass
    return None


def video_cache_store(key, lines, warm=False):
    root = CACHE / 'video-media'
    try:
        root.mkdir(mode=0o700, exist_ok=True)
        path = root / (key + '.json')
        for partial in root.glob('download-*'):
            if time.time() - partial.stat().st_mtime > 300:
                partial.unlink(missing_ok=True)
        for track in (*root.glob('*.mp4'), *root.glob('*.m4a')):
            if not track.with_suffix('.json').exists() and time.time() - track.stat().st_mtime > 300:
                track.unlink(missing_ok=True)
        tracks = [(1, '.mp4')] + ([(2, '.m4a')] if lines[2] else [])
        expiry = time.time() + 900
        for index, _ in tracks:
            exp = parse_qs(urlsplit(lines[index]).query).get('expire', [''])[0]
            if exp.isdecimal():
                expiry = min(expiry, int(exp) - 60)
        if warm:
            local = video_cache_download(root, key, lines, tracks)
            if local:
                lines = local
        atomic(path, json.dumps({'lines': lines, 'expires': expiry}))
        records = sorted(root.glob('*.json'), key=lambda item: item.stat().st_mtime, reverse=True)
        remaining = VIDEO_CACHE_LIMIT
        for index, record in enumerate(records):
            files = [record.with_suffix(ext) for ext in ('.mp4', '.m4a')]
            used = sum(item.stat().st_size for item in files if item.exists())
            if index >= 128 or used > remaining:
                record.unlink(missing_ok=True)
                for item in files:
                    item.unlink(missing_ok=True)
            else:
                remaining -= used
    except OSError:
        pass
    return lines


def video_cache_download(root, key, lines, tracks):
    # Never hold up an initial play for a full download. A warm worker races
    # only against the current clip, with a bounded time and byte budget.
    pending = []
    remaining = VIDEO_ITEM_LIMIT
    end = time.monotonic() + 20
    local = list(lines)
    try:
        if shutil.disk_usage(root).free < VIDEO_ITEM_LIMIT + 32 * 1024 * 1024:
            return None
        context = ssl.create_default_context(cafile=os.environ.get('SSL_CERT_FILE'))
        for index, extension in tracks:
            request = urllib.request.Request(lines[index], headers={'User-Agent': lines[3]})
            target = root / (key + extension)
            with urllib.request.urlopen(request, timeout=5, context=context) as response:
                length = int(response.headers.get('Content-Length', 0))
                if response.status != 200 or not response.geturl().startswith('https://') or not 0 < length <= remaining:
                    return None
                with tempfile.NamedTemporaryFile(dir=root, prefix='download-', delete=False) as output:
                    pending.append((Path(output.name), target))
                    written = 0
                    while written < length and time.monotonic() < end:
                        chunk = response.read(min(128 * 1024, length - written))
                        if not chunk:
                            break
                        output.write(chunk)
                        written += len(chunk)
                    if written != length:
                        return None
                remaining -= length
            local[index] = target.as_posix()
        for temp, target in pending:
            os.replace(temp, target)
        return local
    except (OSError, ValueError, HTTPException):
        return None
    finally:
        for temp, _ in pending:
            temp.unlink(missing_ok=True)


def trailer_source(request, height):
    offset, _, query = request.partition(':')
    if not offset.isdecimal() or not query or len(query) > 200:
        raise ValueError('Invalid trailer search')
    with youtube_client(True) as ydl:
        data = ydl.extract_info('ytsearch15:' + query, download=False)
    candidates = []
    for entry in islice(data.get('entries', []), 15):
        if not isinstance(entry, dict) or entry.get('is_live'):
            continue
        ident, duration = entry.get('id', ''), entry.get('duration')
        if (re.fullmatch(r'[A-Za-z0-9_-]{11}', str(ident)) and
                re.search(r'\btrailer\b', str(entry.get('title', '')), re.IGNORECASE) and
                (duration is None or isinstance(duration, (int, float)) and 15 <= duration <= 360) and
                ident not in candidates):
            candidates.append(ident)
    if candidates:
        start = int(offset) % len(candidates)
        for ident in (candidates[start:] + candidates[:start])[:5]:
            try:
                video_source('https://www.youtube.com/watch?v=' + ident, height=height, trailer=True)
                return
            except Exception as error:
                print('Trailer unavailable:', ident, clean(error, 130), flush=True)
    raise ValueError('No playable trailers for this search')


def video_source(value, television=False, muxed=False, height=720, warm=False, refresh=False, trailer=False):
    if height not in (480,720,1080):
        raise ValueError("Invalid video quality")
    history_path = CACHE / 'video-history.txt'
    history = []
    if television:
        try:
            saved = json.loads(history_path.read_text())
            if isinstance(saved, list):
                history = saved
        except (OSError, ValueError):
            pass
    address = youtube_address(value)
    if '://' in value and not address:
        raise ValueError('Use a public YouTube video or playlist URL')
    if television:
        choices = tv_video_choices(value, address, history)
        if not choices:
            raise ValueError('No new music videos available; change mtv-query.txt')
        address = 'https://www.youtube.com/watch?v=' + choices[0][1]
    elif not refresh and not trailer:
        key = video_cache_key(address or 'ytsearch1:' + value[:220], height, muxed)
        lines = video_cache_read(key, allow_links=True)
        if lines:
            # Prefer a locally warmed canonical clip over a query alias.
            canonical = video_cache_key(lines[4], height, muxed) if lines[4] else key
            local = video_cache_read(canonical, allow_links=False)
            atomic(CACHE / 'video.txt', '\n'.join(local or lines) + '\n')
            return
    options = ydl_options()
    combined = f'best[ext=mp4][vcodec^=avc1][height<={height}][width<=1920][acodec!=none]'
    options['format'] = combined if muxed else (
        f'bestvideo[ext=mp4][vcodec^=avc1][height<={height}][width<=1920]+bestaudio[ext=m4a]/' + combined)
    from yt_dlp import YoutubeDL
    from yt_dlp.extractor.youtube import YoutubeIE, YoutubeSearchIE, YoutubeTabIE
    with YoutubeDL(options, auto_init=False) as ydl:
        for extractor in (YoutubeIE, YoutubeSearchIE, YoutubeTabIE):
            ydl.add_info_extractor(extractor())
        targets = (['https://www.youtube.com/watch?v=' + ident for _, ident in choices[:6]]
                   if television else [address or 'ytsearch1:' + value[:220]])
        for target in targets:
            try:
                key = video_cache_key(target, height, muxed)
                lines = video_cache_read(key, allow_links=True) if television and not refresh else None
                if lines:
                    if warm and lines[1].startswith('https://'):
                        lines = video_cache_store(key, lines, warm=True)
                    atomic(CACHE / 'video.txt', '\n'.join(lines) + '\n')
                    if television:
                        atomic(history_path, json.dumps((history + [target.rsplit('=', 1)[-1]])[-50:]))
                    return
                info = ydl.extract_info(target, download=False)
                if 'entries' in info:
                    info = next((e for e in info['entries'] if e), None)
                if not info or (television and (info.get('is_live') or (info.get('duration') or 0) > 1200)):
                    raise ValueError('Music-video mode requires a clip under 20 minutes, not a live stream')
                if trailer and (info.get('is_live') or not 15 <= (info.get('duration') or 0) <= 360):
                    raise ValueError('Expected a trailer between 15 seconds and 6 minutes')
                formats = info.get('requested_formats') or [info]
                video = next((e for e in formats if e.get('vcodec') not in (None, 'none')), None)
                audio = next((e for e in formats if e.get('vcodec') == 'none' and e.get('acodec') != 'none'), None)
                if not video:
                    raise ValueError('No compatible H.264 music video available')
                def checked(part, limit):
                    value = part.get('url', '') if part else ''
                    if part and (not value.startswith('https://') or len(value) > limit or any(c in value for c in '\r\n\t')):
                        raise ValueError('Invalid video stream address')
                    return value
                url, sound = checked(video, 2046), checked(audio, 16000)
                title = youtube_title(info.get('title'), 150) or 'YouTube video'
                agent = clean(info.get('http_headers', {}).get('User-Agent', 'Mozilla/5.0'), 500)
                ident = info.get('id', '')
                page = ('https://www.youtube.com/watch?v=' + ident
                        if re.fullmatch(r'[A-Za-z0-9_-]{11}', ident) else '')
                lines = [title, url, sound, agent, page]
                if not info.get('is_live'):
                    lines = video_cache_store(key, lines, warm=warm)
                    if page and target != page and lines[1].startswith('https://'):
                        video_cache_store(video_cache_key(page, height, muxed), lines)
                atomic(CACHE / 'video.txt', '\n'.join(lines) + '\n')
                if television and re.fullmatch(r'[A-Za-z0-9_-]{11}', ident):
                    atomic(history_path, json.dumps((history + [ident])[-50:]))
                return
            except Exception as error:
                if not television:
                    raise
                print('MTV candidate failed:', target.rsplit('=', 1)[-1], clean(error, 130), flush=True)
                failures_path = CACHE / 'video-failures.txt'
                try:
                    failures = json.loads(failures_path.read_text())
                    if not isinstance(failures, dict):
                        failures = {}
                except (OSError, ValueError):
                    failures = {}
                failures[target.rsplit('=', 1)[-1]] = time.time()
                atomic(failures_path, json.dumps(dict(list(failures.items())[-100:])))
        raise ValueError('No playable music video among the current candidates')


def preview_source(value, category):
    """Resolve a muted H264 trailer. Reuse the working music-video yt-dlp client."""
    if category not in ('game', 'movie', 'tv', 'anime'):
        raise ValueError('Unsupported trailer category')
    query = clean(value, 100).strip()
    if not query:
        raise ValueError('Empty trailer title')
    suffix = 'gameplay' if category == 'game' else 'official trailer'
    saved = CACHE / 'previews' / (hashlib.sha256(('small-v1:' + category + ':' + query).encode()).hexdigest() + '.json')
    try:
        cached = json.loads(saved.read_text())
        lines = cached['lines']
        if time.time() - cached['time'] < 3600 and len(lines) == 4 and lines[1].startswith('https://'):
            atomic(CACHE / 'preview.txt', '\n'.join(lines) + '\n')
            print('Preview resolved from cache', flush=True)
            return
    except (OSError, ValueError, KeyError, TypeError):
        pass
    options = ydl_options(flat=True)
    # Flat search matches the working music browser: do not resolve each
    # search hit before trying candidate videos individually.
    # The inset is only 232 pixels wide. Prefer a video-only 144p source;
    # reducing the decoded source matters more than shrinking the output BMP.
    options['format'] = ('bestvideo[vcodec^=avc1][height<=144]/'
                         'bestvideo[vcodec^=avc1][height<=240]/'
                         'bestvideo[vcodec^=avc1][height<=360]/best[vcodec^=avc1][height<=360]')
    from yt_dlp import YoutubeDL
    from yt_dlp.extractor.youtube import YoutubeIE, YoutubeSearchIE, YoutubeTabIE
    with YoutubeDL(options, auto_init=False) as ydl:
        for extractor in (YoutubeIE, YoutubeSearchIE, YoutubeTabIE):
            ydl.add_info_extractor(extractor())
        listing = ydl.extract_info('ytsearch8:' + query + ' ' + suffix, download=False)
        candidates = [e for e in (listing.get('entries') or []) if e and
                      re.fullmatch(r'[A-Za-z0-9_-]{11}', e.get('id', ''))
                      and not e.get('is_live')
                      and (e.get('duration') or 0) <= 1200]
        print('Preview search:', query, suffix, 'candidates=', len(candidates), flush=True)
        for item in candidates[:6]:
            try:
                info = ydl.extract_info('https://www.youtube.com/watch?v=' + item['id'], download=False)
                formats = info.get('requested_formats') or [info]
                selected = next((fmt for fmt in formats if
                                 str(fmt.get('vcodec', '')).startswith('avc1')
                                 and 0 < (fmt.get('height') or 0) <= 360), None)
                if not selected:
                    print('Preview skipped: no AVC stream compatible with decoder:', item['id'], flush=True)
                    continue
                url = selected.get('url', '')
                if not url.startswith('https://') or len(url) >= 2046 or any(c in url for c in '\r\n\t'):
                    print('Preview skipped: invalid URL:', item['id'], flush=True)
                    continue
                agent = clean(info.get('http_headers', {}).get('User-Agent', 'Mozilla/5.0'), 500)
                lines = [
                    clean(info.get('title'), 120), url, agent,
                    'https://www.youtube.com/watch?v=' + item['id']]
                atomic(CACHE / 'preview.txt', '\n'.join(lines) + '\n')
                saved.parent.mkdir(parents=True, exist_ok=True)
                atomic(saved, json.dumps({'time': time.time(), 'lines': lines}))
                for old in sorted(saved.parent.glob('*.json'), key=lambda p: p.stat().st_mtime, reverse=True)[12:]:
                    old.unlink()
                print('Preview resolved:', item['id'], selected.get('height'), flush=True)
                return
            except Exception as error:
                print('Preview candidate failed:', item['id'], clean(error, 130), flush=True)
    raise ValueError('No compatible AVC trailer stream')

def youtube_client(flat=False):
    from yt_dlp import YoutubeDL
    from yt_dlp.extractor.youtube import YoutubeIE, YoutubeSearchIE, YoutubeTabIE
    client = YoutubeDL(ydl_options(flat), auto_init=False)
    for extractor in (YoutubeIE, YoutubeSearchIE, YoutubeTabIE):
        client.add_info_extractor(extractor())
    return client

def atomic(path, text):
    tmp = path.with_suffix(path.suffix + '.next')
    tmp.write_text(text, encoding='utf-8')
    os.replace(tmp, path)

def run(args):
    CACHE.mkdir(mode=0o700, exist_ok=True)
    if len(args) == 2 and args[0] == 'guest-karaoke':
        query = args[1].strip()[:120]
        if not query:
            raise ValueError('Enter a song or artist')
        with youtube_client(True) as ydl:
            listing = ydl.extract_info('ytsearch12:' + query + ' karaoke lyrics', download=False)
            seen = set()
            for item in islice(listing.get('entries', []), 12):
                if not item or item.get('is_live'):
                    continue
                ident = item.get('id') or ''
                title = youtube_title(item.get('title'), 159)
                if title and re.fullmatch(r'[A-Za-z0-9_-]{11}', ident) and ident not in seen:
                    seen.add(ident)
                    print(ident + '\t' + title)
        return
    if args == ['library']:
        for row in library_rows():
            print('\t'.join(row))
        return
    if len(args) == 3 and args[0] == 'trailer':
        trailer_source(args[1], int(args[2])); return
    if len(args) == 3 and args[0] == 'preview':
        preview_source(args[2], args[1]); return
    if len(args) in (2,3) and args[0] in ('video', 'video-muxed', 'tv-video', 'tv-video-muxed', 'tv-video-warm', 'video-refresh'):
        video_source(args[1], television=args[0].startswith('tv-'), muxed=args[0].endswith('muxed'), height=int(args[2]) if len(args)==3 else 720, warm=args[0].endswith('-warm'), refresh=args[0].endswith('-refresh')); return
    if args == ['next']:
        recommendations(); return
    if args[0] == 'resolve' and len(args) == 3:
        resolve(args[1], args[2]); return
    if len(args) == 2 and args[0] == 'radio':
        for row in radio_tracks(args[1]):
            print('\t'.join(clean(cell, 220) for cell in row))
        return
    if len(args) == 2 and args[0] == 'discover-current':
        for row in discover_current(args[1]):
            print('\t'.join(clean(cell, 220) for cell in row))
        return
    if len(args) != 2 or args[0] not in ('search', 'discover'):
        raise ValueError('Invalid music command')
    query = args[1].strip()[:220]
    if not query:
        raise ValueError('Enter a song or artist before searching')
    key = hashlib.sha256(query.encode()).hexdigest()
    cached = CACHE / (key + '.json')
    rows = None
    if cached.exists() and time.time() - cached.stat().st_mtime < 7200:
        try:
            rows = json.loads(cached.read_text())
        except (ValueError, OSError):
            pass
    if rows is None:
        rows = search(query)
        atomic(cached, json.dumps(rows))
        # Three recent result screens; no growing library daemon/database.
        for old in sorted((p for p in CACHE.glob('*.json') if p != cached and re.fullmatch(r'[0-9a-f]{64}\.json', p.name)), key=lambda p: p.stat().st_mtime, reverse=True)[2:]:
            old.unlink(missing_ok=True)
    if args[0] == 'discover':
        recent = {row[:2] for row in recent_rows()}
        rows = [row for row in rows if isinstance(row, (tuple, list)) and len(row) == 4 and tuple(row[:2]) not in recent]
        random.shuffle(rows)
    for row in rows[:MAX_ROWS]:
        if isinstance(row, (list, tuple)) and len(row) == 4:
            print('\t'.join(clean(cell, 220) for cell in row))

if __name__ == '__main__':
    try:
        run(sys.argv[1:])
    except Exception as error:
        CACHE.mkdir(mode=0o700, exist_ok=True)
        atomic(CACHE / ('browse-error.txt' if os.environ.get('FLXTR_MUSIC_BROWSE') else 'error.txt'), clean(str(error), 180))
        print('Music lookup failed: ' + clean(str(error), 180), file=sys.stderr)
        sys.exit(1)
