"""Estimate major and minor chord cues from a karaoke backing mix."""

import subprocess


CHORD_ROOTS = ("C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B")
RATE = 8000
HOP = RATE // 2
WINDOW = HOP
FFT_SIZE = 2 * RATE


def detect_chords(samples):
    import numpy as np

    frequencies = np.fft.rfftfreq(FFT_SIZE, 1 / RATE)
    bins = np.flatnonzero((frequencies >= 55) & (frequencies <= 1400))
    notes = np.rint(69 + 12 * np.log2(frequencies[bins] / 440)).astype(int) % 12
    window = np.hanning(WINDOW)
    previous = None
    start = 0
    for offset in range(0, len(samples), HOP):
        frame = np.zeros(WINDOW)
        chunk = samples[offset:offset + WINDOW]
        frame[:len(chunk)] = chunk
        chord = None
        if np.sqrt(np.mean(frame ** 2)) >= 0.005:
            spectrum = np.abs(np.fft.rfft(frame * window, n=FFT_SIZE))
            peaks = bins[(spectrum[bins] > spectrum[bins - 1]) &
                         (spectrum[bins] >= spectrum[bins + 1])]
            chroma = np.bincount(notes[peaks - bins[0]], weights=spectrum[peaks],
                                 minlength=12)
            if chroma.sum():
                ordered = []
                for root, name in enumerate(CHORD_ROOTS):
                    for third, suffix in ((4, ""), (3, "m")):
                        tones = chroma[[root, (root + third) % 12, (root + 7) % 12]]
                        if tones.min() >= 0.08 * tones.max():
                            ordered.append((tones.sum() + 0.12 * tones[0], name + suffix))
                ordered.sort(reverse=True)
                if ordered and ordered[0][0] >= 0.54 * chroma.sum():
                    if len(ordered) == 1 or ordered[0][0] - ordered[1][0] >= 0.05 * chroma.sum():
                        chord = ordered[0][1]
        if chord != previous:
            if previous is not None:
                yield start, offset / RATE, previous
            start, previous = offset / RATE, chord
    if previous is not None:
        yield start, len(samples) / RATE, previous


def read_chords(source, audio_track, ffmpeg):
    try:
        import numpy as np
    except ImportError as error:
        raise ValueError("Chord detection requires NumPy in the karaoke Python environment") from error

    pcm = subprocess.check_output([
        ffmpeg, "-v", "error", "-nostdin", "-i", str(source), "-map", f"0:a:{audio_track}",
        "-vn", "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-",
    ])
    return list(detect_chords(np.frombuffer(pcm, dtype="<f4")))


def write_chords(source, audio_track, ffmpeg, output):
    cues = read_chords(source, audio_track, ffmpeg)
    if not cues:
        return False

    def timestamp(seconds):
        minutes, remainder = divmod(round(seconds * 1000), 60000)
        hours, minute = divmod(minutes, 60)
        second, ms = divmod(remainder, 1000)
        return f"{hours:02}:{minute:02}:{second:02},{ms:03}"

    output.write_text("".join(
        f"{index}\n{timestamp(start)} --> {timestamp(end)}\n{chord}\n\n"
        for index, (start, end, chord) in enumerate(cues, 1)
    ), encoding="ascii")
    return True
