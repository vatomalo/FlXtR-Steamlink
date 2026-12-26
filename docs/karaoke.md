# Karaoke on Steam Link

## FlXtR player on Steam Link

Open **Settings → Karaoke → Karaoke Library** to play imported songs. The
same settings tab lets you turn **Lyric Guide**, **Pitch Guide**, and
**Chord Guide** on or off independently. Lyrics start on and show Hanzi with
pinyin in the upper half of the picture. Pitch and chords are estimates and
start off.

**Microphone on TV** plays the SingStar microphones through the TV during
karaoke songs, at 50 to 200% volume or off. It also sets voice passthrough in
UltraStar. The playback menu opens with
**Start** on a controller or **Tab** on a keyboard.

Generate a matching video and FlXtR timing file in one command. The job uses
FFmpeg, NumPy, and Whisper with its local model. A timed Whisper JSON file can
be reused with `--transcript`. Choose an ASCII basename for the two files.

```sh
python3 tools/karaoke_job.py source.mp4 karaoke-example.mp4 \
  --native-guide --title 'Song' --artist 'Artist'
```

Upload both `karaoke-example.mp4` and `karaoke-example.flxguide` through
FlXtR's regular phone setup. Keep the basenames identical. The player draws
upcoming pitch bars, the current lyric phrase, and chord labels from the
guide. Steam Link renders Chinese lyrics and Mandarin pinyin on two lines
when the guide includes both. FlXtR uses the font in the installed UltraStar
package or a font at `assets/karaoke-cjk.ttf`. For a portable sing-along
video, export with burned-in lyrics.

## Sing guides for YouTube karaoke

On Steam Link, **Settings → Music → MTV Genre → Karaoke + Genre** adds karaoke
tracks played by MTV to the installed UltraStar Deluxe song library. The
same applies when the weighted mix selects the karaoke genre. SkyLoft keeps
the aligned chart so the background export can reuse it. Select **Settings →
Karaoke → Open UltraStar** to play and score imported songs. Exiting UltraStar
returns to the Karaoke tab.

When a karaoke video is queued by a guest, preloaded by MTV or played, the
Steam Link asks SkyLoft for its guide. **Preparing Guide** stays visible while
FlXtR waits. The pitch bars, lyric line and chords appear when the guide
arrives, even partway into the song. A cached guide loads quickly. First-time
analysis can take several minutes, so preload songs before a karaoke session
or use local videos with a matching guide.

The service uses a community UltraStar chart from [USDB](https://usdb.animux.de)
when it finds one, otherwise it finds the original sung recording on YouTube
and separates the vocals (Demucs). Line-timed lyrics published on
[LRCLIB](https://lrclib.net) are matched to the singer; without them Whisper
listens for the words. One note is estimated per word. Either is lined up with the karaoke video by time warping, so
a shorter edit, a slightly different tempo or a transposed key still matches.

Start or update the service on SkyLoft with `scripts/run-karaoke-guides.sh`.
To use USDB charts, save `{"user": "...", "password": "..."}` for a free USDB
account as `/opt/dockers/storage/karaoke-guides/usdb.json`. Check progress at
`http://100.69.7.81:43940/status`; the Link logs to `karaoke-guides.log`.

## Guest video queue

On Steam Link, select **Settings → Karaoke → Guest Karaoke**. On desktop,
use **Settings → Music → Guest Karaoke** or **Ctrl+K**. Everyone on the
same network can scan the code, search for karaoke videos, and add songs
to the shared queue. Phones show the upcoming songs as the queue changes.

Press **A** on the TV to play the next song, **X** to skip the queued song,
or **B** between videos to close the guest session. The QR remains in the
top-right corner during FlXtR karaoke video playback, including when the
playback menu is open.

This session plays karaoke videos through FlXtR. The separate UltraStar
Deluxe song library uses its own player and scoring.

Place a UTF-8 `karaoke-setlist.tsv` in the FlXtR app directory to show
**Prepared songs** on the guest page. Each line contains a YouTube video ID
and a title separated by a tab. Add a third field of `zh` for a Mandarin song
to request matching Hanzi and pinyin guides. FlXtR plays a matching
`phone-files/karaoke-yt-VIDEO_ID.mp4` and `.flxguide` pair directly from the
device when a guest queues that video ID.

## Mandarin classics queue

[`mandarin-classics-queue.tsv`](mandarin-classics-queue.tsv) is a list of 51
songs worth having: titles in Traditional and Simplified characters with
tone-marked Pinyin, artist, era and language. It emphasizes Andy Lau and male
Mandarin classics from the 1970s through 1990s. It is a list to work from: the
songs are not installed, and FlXtR does not read the file.

## Generate a chart

For a song with singing but no chart, run the generator on a desktop with
FFmpeg and the local OpenAI Whisper CLI. Give it the original mix or an
isolated lead-vocal recording aligned with the video you plan to play.
Use `--language zh` for Chinese transcription. If the source already has a
Whisper JSON file with word timestamps, pass `--transcript lyrics.json` to reuse
it. [OpenAI Whisper installation](https://github.com/openai/whisper)

```sh
python3 tools/karaoke_chart.py '歌曲.txt' --title '歌曲' --artist '歌手' \
  --audio '歌曲-original.mkv' --language zh
```

The generator writes a UTF-8 draft with timing and one estimated pitch per
Whisper word. It marks cues with uncertain pitch as freestyle. Review the
lyrics and notes in UltraStar's song editor before scoring, especially when
the singer stretches a word across several notes. Multiple singers in a mix
can require separate vocal stems and manual duet editing.

If you downloaded timed SRT or WebVTT lyrics, use them to make a sing-along
chart. Each caption becomes one freestyle line.

```sh
python3 tools/karaoke_chart.py '歌曲.txt' --title '歌曲' --artist '歌手' \
  --captions '歌曲.zh.vtt'
```

Pass the resulting TXT to the importer with `--chart`. For a backing track
with no captions, use the aligned original vocal recording to generate the
chart. Videos with lyrics already on screen can be played directly.

## Generate a karaoke video on SkyLoft

With FFmpeg and Whisper installed on SkyLoft, copy the completed yt-dlp
download there and generate the lyrics, pitch bars, chord cues, and practice video with
one command. The command also works on another machine with those dependencies.

```sh
python3 tools/karaoke_job.py song.mp4 karaoke-song.mp4 \
  --title 'Song' --artist 'Artist' --language en
```

The job estimates major and minor chord labels from the playback mix and
shows them in the video. It leaves uncertain sections blank. Lyrics and
vocal notes are drafts, and phrases with uncertain pitch use freestyle timing.

To make a native, scorable UltraStar song folder in the same job, use
`--ultrastar` with a new directory as the output.

```sh
python3 tools/karaoke_job.py song.mp4 "$HOME/Karaoke/Song" \
  --ultrastar --title 'Song' --artist 'Artist' --language en
```

Use `--vocals` for a separate aligned vocal stem, or `--vocal-track` to
analyze a different audio stream. Use `--audio-track` to choose which stream
plays in the output. Copy the result into the Steam Link app's `phone-files/`
directory when running the local-file job directly.

For a URL, SkyLoft can download, render, and send the result to Steam Link
in one command:

```sh
/opt/dockers/storage/projects/FlXtR/karaoke/bin/karaoke-send 'VIDEO_URL' --language en
```

The SkyLoft installation uses the existing SSH login for the Steam Link and
puts the finished MP4 in the FlXtR phone remote's file list. Omit
`--language` to let Whisper detect it. `tools/karaoke_send.py` can also
run on a self-hosted machine with yt-dlp, FFmpeg, FFprobe, the karaoke job,
and an SSH login for its own Steam Link. Pass `--ultrastar` to the sender
to deliver the generated song directly to the UltraStar library instead of
the FlXtR file list.

## UltraStar Deluxe

Use `--ultrastar` to export directly to UltraStar Deluxe's song library. This
mode needs an absolute-timing UltraStar v1 chart with title and artist headers
and FFmpeg with libx264 and libmp3lame. It keeps the chart's pitch and duet
data and writes the lyrics as UTF-8 so UltraStar can render and score them.

```sh
python3 tools/karaoke.py '歌曲.mkv' "$HOME/Karaoke/歌曲" --ultrastar \
  --chart '歌曲.txt' --audio-track 0 --accompaniment-track 1
```

Create the library directory before exporting. Set `SongDir1` under
`[Directories]` in UltraStar Deluxe's `config.ini` to the library directory and
restart the game. Use the recording settings to assign the stereo receiver's
channels to players, and the sound settings to enable microphone playback.
[UltraStar Deluxe configuration](https://usdx.eu/docs/config-ini/)

In the example, track 0 is the original mix and track 1 is the accompaniment.
For a split-stereo source, use `--audio-channel left --accompaniment-channel
right` if the mixes are in that order. The importer writes `#AUDIO` and
`#INSTRUMENTAL`, so recent UltraStar Deluxe versions can toggle between them
with **K** during singing. The **Tab** menu also exposes the volume controls.
[UltraStar Deluxe instrumental controls](https://github.com/UltraStar-Deluxe/USDX/issues/1360)

This export targets an installed UltraStar Deluxe runtime. The Steam Link is
ARMv7 and exposes EGL and OpenGL ES. An ARMv7 hard-float build was produced
using `flxtr-steamlink-builder:skyloft` with the Steam Link SDK mounted.
The [SDL/OpenGL ES patch](../patches/ultrastardx-steamlink-gles.patch) removes
the X11 dependency when building with `-dSTEAMLINK`. Apply it in the
UltraStar source checkout with `git apply --ignore-space-change` to handle
the upstream Pascal files that use CRLF.

The portable build is at
`build/steamlink-ultrastar/ultrastardx-steamlink-armv7.tar.gz`.
Extract the `ultrastardx/` directory into the FlXtR app directory on Steam Link.
The launcher opens `ultrastardx/songs` and uses `ultrastardx/config.ini`.
Its `run.sh` selects OpenGL ES and Marvell SDL playback. The ARM executable
loaded its bundled libraries and ran `-help` under Cortex-A9 emulation.
Graphics, playback, and scoring still need a hardware run.

For the shader video path, apply
[`ultrastardx-yuv-shader.patch`](../patches/ultrastardx-yuv-shader.patch) after
the GLES patch. Unscaled YUV420P/YUVJ420P frames upload as three luminance
textures and the fragment shader converts them to RGB; other formats and
resized frames keep the existing CPU conversion. H.264 decoding remains on the
CPU, so this cuts conversion and upload work but does not provide hardware
video decoding. A GLES device run is needed to confirm shader compatibility
and measure the frame rate on the Steam Link.

The Steam Link SDL probe reported one output and zero inputs on the Marvell
driver, and one input and zero outputs on ALSA. UltraStar Deluxe's PortAudio
build uses SDL for playback and PortAudio for capture. A cross-built PortAudio
probe captured 48,000 stereo frames from the SingStar receiver on the device.
[UltraStar Deluxe build requirements](https://github.com/UltraStar-Deluxe/USDX/blob/master/COMPILING.md)

Build the ARMv7 PortAudio library from a PortAudio v19.7.0 source checkout
with the Steam Link SDK. The library and headers go under
`build/steamlink-karaoke-audio/install/`.

```sh
STEAMLINK_SDK_PATH=/path/to/steamlink-sdk \
  bash scripts/build-steamlink-karaoke-audio.sh /path/to/portaudio
```

## FlXtR video playback

Prepare yt-dlp downloads on a desktop with Python 3.10 or newer and FFmpeg with
libx264 and libass. Install Noto Sans CJK for the lyric overlay. Use
`--font "Noto Sans CJK TC"` if you prefer Traditional Chinese glyph forms.
FFmpeg renders the lyrics into the video, so the Steam Link needs no CJK fonts.

```sh
yt-dlp --no-playlist -o '%(title)s.%(ext)s' 'VIDEO_URL'
python3 tools/karaoke.py '歌曲.mkv' karaoke-song.mp4 --chart '歌曲.txt'
```

Add `--pitch-guide` to show the chart's target vocal notes above the timed
lyrics. Higher bars represent higher notes, bar length shows how long to hold
each note, and a moving line tracks the current time. Each duet part has its
own lane. Upcoming lyrics and notes can appear up to 1.5 seconds ahead of the
first note. Caption-only charts still show lyrics. The MP4 uses the chart's
target pitches for practice. Use a native UltraStar export for microphone
feedback and scoring.

```sh
python3 tools/karaoke.py '歌曲.mkv' karaoke-practice.mp4 --chart '歌曲.txt' --pitch-guide
```

Leave out `--chart` for a KTV video with lyrics already on screen. The importer
accepts absolute-timing UltraStar v1 charts, including P1/P2 duets. It sweeps
through each timed lyric segment, so character-by-character highlighting needs
one timed note per character. Titles, paths, and lyrics can contain Simplified or
Traditional Chinese. Charts use UTF-8 by default. Use `--encoding gb18030` or
`--encoding big5` for older files. Use `--offset-ms` to align the chart to the
downloaded edit. A positive offset delays the lyrics.

For a KTV file with separate original-vocal and accompaniment tracks, choose the
audio stream at import with `--audio-track 0` or `--audio-track 1`. For a file that
stores the two mixes in a stereo pair, use `--audio-channel left` or
`--audio-channel right`. Import two copies to keep both mixes. Track and channel
order come from the source file. The output contains a single stereo AAC mix.

Put the finished file under the FlXtR app's `phone-files/` directory. Use an ASCII
basename there because the existing Steam Link player validates local filenames.

```sh
./greenlink-player phone-files/karaoke-song.mp4 --subtitles off
```

## SingStar capture

The connected Nam Tai wireless receiver (USB `1415:0020`) enumerates on Steam
Link firmware kernel `3.8.13-mrvl` as an ALSA USB Audio capture device.
A four-second hardware probe captured both channels as signed 16-bit PCM at
48 kHz. The channel-to-handset mapping can be checked by speaking into one
handset at a time while running the probe.

```sh
STEAMLINK_SDK_PATH=/path/to/steamlink-sdk bash scripts/build-steamlink-singstar.sh
```

Copy `build/steamlink-singstar-probe` to the Steam Link and run it with the card
ID shown by `cat /proc/asound/cards`.

```sh
./steamlink-singstar-probe hw:CARD=Mic121114882,DEV=0
```

The probe measures capture levels. Full singing sessions with monitoring and
scoring still need validation on the Steam Link.
