# Karaoke on Steam Link

## Mandarin classics queue

[`mandarin-classics-queue.tsv`](mandarin-classics-queue.tsv) is a 51-title
curation queue with Traditional and Simplified titles, tone-marked title
Pinyin, artist, era, and language. It emphasizes Andy Lau and male Mandarin
classics from the 1970s through 1990s. The guest karaoke page exposes all 51
titles. **Find karaoke** searches SkyLoft; **Add** queues an online result for
playback and requests its paired Hanzi/Pinyin guide. **Queue SkyLoft download**
downloads and prepares the full song on SkyLoft, then saves it in FlXtR's
UltraStar library when ready. These tracks are generated as requested rather
than preinstalled. A phone's Chinese keyboard or Pinyin can be used for free-form
search.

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
the X11 dependency when building with `-dSTEAMLINK`.

The portable build is at
`build/steamlink-ultrastar/ultrastardx-steamlink-armv7.tar.gz`.
Its `run.sh` selects OpenGL ES and Marvell SDL playback. The ARM executable
loaded its bundled libraries and ran `-help` under Cortex-A9 emulation.
Graphics, playback, and scoring still need a hardware run.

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

The probe measures capture levels only. Live vocal monitoring, pitch scoring,
and switching vocal mixes during playback still need player integration.
