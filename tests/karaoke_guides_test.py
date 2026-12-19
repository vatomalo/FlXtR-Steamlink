import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import karaoke_guides


class KaraokeGuidesTest(unittest.TestCase):
    def test_chinese_karaoke_label_is_removed_from_search_terms(self):
        self.assertEqual(karaoke_guides.song_from_title("歌手 － 歌曲 卡拉ＯＫ版"), ("歌手", "歌曲"))

    def test_title_uses_translated_artist_and_song_after_generic_mv_label(self):
        self.assertEqual(karaoke_guides.song_from_title("MV (ZUTOMAYO - Medianoche)"),
                         ("ZUTOMAYO", "Medianoche"))
        self.assertEqual(karaoke_guides.song_from_title("歌手 - 歌曲 (Translated Artist - Song)"),
                         ("歌手", "歌曲"))

    def test_original_matching_preserves_chinese_names_and_ignores_backing_tracks(self):
        videos = [
            {"id": "abcdefghijk", "title": "歌手歌曲 (Official Audio)", "duration": 120},
            {"id": "lmnopqrstuv", "title": "無關歌手 - 無關歌曲 (Official Audio)",
             "channel": "無關歌手 - Topic", "duration": 120},
            {"id": "12345678901", "title": "歌手歌曲伴奏版 (Official Audio)", "duration": 120},
            {"id": "12345678902", "title": "歌手歌曲", "duration": 122},
        ]
        search = subprocess.CompletedProcess([], 0, stdout=json.dumps({"entries": videos}))
        with patch.object(karaoke_guides.subprocess, "run", return_value=search):
            original = karaoke_guides.search_original("歌手", "歌曲", 120, "abcdefghijk")
        self.assertEqual(original, "https://www.youtube.com/watch?v=12345678902")

    def test_original_matching_keeps_english_artist_and_song_coverage(self):
        videos = [
            {"id": "lmnopqrstuv", "title": "Another Song (Official Audio)",
             "channel": "An Artist - Topic", "duration": 120},
            {"id": "12345678902", "title": "It’s This Song", "channel": "An Artist - Topic", "duration": 120},
        ]
        search = subprocess.CompletedProcess([], 0, stdout=json.dumps({"entries": videos}))
        with patch.object(karaoke_guides.subprocess, "run", return_value=search):
            original = karaoke_guides.search_original("An Artist", "It's This Song", 120, "abcdefghijk")
        self.assertEqual(original, "https://www.youtube.com/watch?v=12345678902")

    def test_album_upload_may_name_the_artist_in_another_script(self):
        videos = [{"id": "lmnopqrstuv", "title": "另一首歌", "channel": "Jackie Chan - Topic", "duration": 120},
                  {"id": "12345678902", "title": "男兒當自強", "channel": "Jackie Chan - Topic", "duration": 120}]
        search = subprocess.CompletedProcess([], 0, stdout=json.dumps({"entries": videos}))
        with patch.object(karaoke_guides.subprocess, "run", return_value=search):
            self.assertTrue(karaoke_guides.search_original("成龍", "男兒當自強", 120, "abcdefghijk").endswith("12345678902"))

    def test_misheard_words_locate_the_published_lyrics(self):
        texts = ["宁静的小村外", "出生在六零年代", "十来岁到城市", "不怕那太阳晒", "努力在七零年代",
                 "朋友们不用去灌溉", "转眼间那么快", "又到了八零年代", "三十岁到头来", "不算好也不坏"]
        lines = [(20.0 + 4 * i, text) for i, text in enumerate(texts)]
        said = ["寧靜的小村外", "出生在六年年代", "十來歲到城市", "不怕那太陽在", "獨立在七年年代",
                "朋友們不用去灌溉", "春年間那麼快", "又到了八年年代", "三四歲到頭來", "不算好也不壞"]
        heard = karaoke_guides.sounds([word for i, text in enumerate(said)
                                       for word in karaoke_guides.lyric_words(23.0 + 4 * i, 26.5 + 4 * i, text)])
        share, lag = karaoke_guides.heard_lag(lines, heard)
        self.assertGreaterEqual(share, 0.6)
        self.assertAlmostEqual(lag, 3, delta=0.6)
        other = [(start, "一二三四五六七") for start, _ in lines]
        self.assertEqual(karaoke_guides.heard_lag(other, heard)[0], 0)

    def test_usdb_rejects_a_different_chinese_chart(self):
        page = ("<tr><td>另一位歌手</td><td>另一首歌</td>"
                '<td><a href="?link=detail&amp;id=1">Show</a></td></tr>'
                "<tr><td>歌手</td><td>歌曲</td>"
                '<td><a href="?link=detail&amp;id=2">Show</a></td></tr>')
        usdb = karaoke_guides.Usdb("", "")
        usdb.ready = True
        with patch.object(usdb, "post", return_value=page):
            self.assertEqual(usdb.find("歌手", "歌曲"), 2)
            self.assertIsNone(usdb.find("歌手", "不存在的歌曲"))

    def test_overlay_precedes_exports_and_each_mode_is_deduplicated(self):
        with tempfile.TemporaryDirectory() as directory, patch.object(karaoke_guides.threading, "Thread"):
            service = karaoke_guides.Service(Path(directory), "small")
            self.assertEqual(service.request("abcdefghijk", "歌手 - 你好", ultrastar=True), "queued")
            self.assertEqual(service.request("abcdefghijk", "歌手 - 你好", ultrastar=True), "working")
            self.assertEqual(service.request("lmnopqrstuv", "歌手 - 世界", ultrastar=True), "queued")
            self.assertEqual(service.request("abcdefghijk", "歌手 - 你好"), "queued")
            self.assertEqual(service.request("abcdefghijk", "歌手 - 你好"), "working")
            self.assertEqual(service.jobs.get_nowait(), (False, 2, "abcdefghijk", "歌手 - 你好", False))
            self.assertEqual(service.jobs.get_nowait(), (True, 0, "abcdefghijk", "歌手 - 你好", False))
            self.assertEqual(service.jobs.get_nowait(), (True, 1, "lmnopqrstuv", "歌手 - 世界", False))

    def test_transient_download_failures_and_corrected_titles_can_retry(self):
        video = "abcdefghijk"
        with tempfile.TemporaryDirectory() as directory, patch.object(karaoke_guides.threading, "Thread"):
            service = karaoke_guides.Service(Path(directory), "small")
            failure = service.failure_path(video, True)
            failure.write_text(json.dumps({"title": "MV (歌手 - 你好)",
                                           "reason": "cannot tell the song from the video title"}))
            self.assertIsNone(service.failed(video, True, "MV (歌手 - 你好)"))
            failure.write_text(json.dumps({"title": "歌手 - 世界", "reason": "no original recording found"}))
            self.assertIsNotNone(service.failed(video, True, "歌手 - 世界"))
            self.assertIsNone(service.failed(video, True, "歌手 - 你好"))
            failure.write_text(json.dumps({"title": "歌手 - 你好", "reason": "yt-dlp download failed"}))
            self.assertIsNotNone(service.failed(video, True, "歌手 - 你好"))
            earlier = time.time() - karaoke_guides.DOWNLOAD_RETRY - 1
            os.utime(failure, (earlier, earlier))
            self.assertIsNone(service.failed(video, True, "歌手 - 你好"))

    def test_import_reuses_exact_duet_chart_from_native_guide(self):
        class Mapping:
            shift = 2

            def __call__(self, seconds):
                return seconds + 0.5

        chart = ("#TITLE:你好\n#ARTIST:歌手\n#BPM:1500\nP1\n: 100 40 5 你好\nF 145 20 0 世界\n- 165\n"
                 "P2\n* 100 30 -1 重唱\nE\n")
        video = "abcdefghijk"
        title = "歌手 - 你好"
        with tempfile.TemporaryDirectory() as directory, patch.object(karaoke_guides.threading, "Thread"):
            data = Path(directory)
            service = karaoke_guides.Service(data, "small")
            with (
                patch.object(karaoke_guides, "download_audio", return_value=Path("fixture.webm")),
                patch.object(karaoke_guides, "decode", return_value=[0]),
                patch.object(karaoke_guides, "chroma"),
                patch.object(karaoke_guides, "search_original"),
                patch.object(karaoke_guides, "lrclib", return_value=[]),
                patch.object(karaoke_guides, "align", return_value=Mapping()),
                patch.object(karaoke_guides, "separate_vocals"),
                patch.object(karaoke_guides, "generated_chart", return_value=(chart, "en", "generated")) as generate,
                patch("karaoke_chords.read_chords", return_value=[]),
            ):
                service.prepare(video, title, False)
                generate.assert_called_once()

            native = (data / "guides" / f"{video}.flxguide").read_text()
            self.assertIn("N\t1500\t1900\t7", native)
            chart_path = data / "charts" / f"{video}.txt"
            aligned = chart_path.read_text()
            self.assertIn("P1\n: 150 40 7 你好\nF 195 20 2 世界", aligned)
            self.assertIn("P2\n* 150 30 1 重唱", aligned)
            with patch.object(karaoke_guides, "make_guide") as analyze, patch.object(karaoke_guides, "export_song") as export:
                service.prepare(video, title, True)
                analyze.assert_not_called()
                self.assertEqual(export.call_args.args[1], chart_path)
                self.assertEqual(export.call_args.args[3], data / "songs" / f"{video}.tar")

    def test_pinyin_rows_share_hanzi_timing_and_keep_other_cues(self):
        raw = ("FLXTR-KARAOKE-1\nL\t400\t800\t你好\nN\t460\t650\t0\n"
               "L\t900\t1200\tworld\n")
        with patch.object(karaoke_guides, "pinyin_text", side_effect=["nǐ hǎo", ""]):
            paired = karaoke_guides.guide_with_pinyin(raw)
        self.assertEqual(paired, raw.replace("你好\n", "你好\nR\t400\t800\tnǐ hǎo\n"))
        self.assertEqual(karaoke_guides.guide_with_pinyin(paired), paired)

    def test_long_transcript_segments_become_sung_lines(self):
        words = [(10, 10.4, "a"), (10.5, 31, "b"), (31.2, 31.6, "c"), (31.7, 32, "d")]
        self.assertEqual(karaoke_guides.sung_lines(words),
                         [[(10, 10.4, "a"), (10.5, 13.0, "b")], [(31.2, 31.6, "c"), (31.7, 32, "d")]])
        steady = [(i * 0.5, i * 0.5 + 0.5, str(i)) for i in range(40)]
        lines = karaoke_guides.sung_lines(steady)
        self.assertEqual([word for line in lines for word in line], steady)
        self.assertTrue(all(line[-1][1] - line[0][0] <= karaoke_guides.LINE_LENGTH for line in lines))

    @unittest.skipUnless(importlib.util.find_spec("numpy"), "needs NumPy")
    def test_published_lyrics_follow_the_singer(self):
        import numpy as np
        rows = "\n".join(f"[00:{i * 5 + 2:02d}.00] 你好世界{i}" for i in range(10))
        lines = karaoke_guides.parse_lrc("[ar:歌手]\n[00:00.00] 作詞：某人\n" + rows + "\n[00:55.00]")
        self.assertEqual(lines[1], (2.0, "你好世界0"))
        track = karaoke_guides.PitchTrack.__new__(karaoke_guides.PitchTrack)
        track.midi = np.full(6000, np.nan)
        for i in range(10):                       # sung 1.5 s later than published, for 3 s
            track.midi[350 + i * 500:650 + i * 500] = 60
        placed = karaoke_guides.place_lyrics([lines], track, 60)
        self.assertEqual(len(placed), 10)
        for i, (start, end, words) in enumerate(placed):
            self.assertAlmostEqual(start, 3.5 + i * 5, delta=0.2)
            self.assertAlmostEqual(end, 6.65 + i * 5, delta=0.2)
            self.assertEqual(words, f"你好世界{i}")
        track.midi[:] = 60
        self.assertIsNone(karaoke_guides.place_lyrics([lines], track, 60))
        self.assertEqual([w for _, _, w in karaoke_guides.lyric_words(0, 4, "我 love you")], ["我 ", "love ", "you"])

    def test_artist_and_song_are_put_in_order(self):
        known = [{"artistName": "John Lennon", "trackName": "Imagine"}]

        def search(artist_name, track_name):
            return known if (artist_name.lower(), track_name.lower()) == ("john lennon", "imagine") else []

        with patch.object(karaoke_guides, "lrclib", side_effect=search):
            self.assertEqual(karaoke_guides.proper_names("IMAGINE", "John Lennon"), ("John Lennon", "Imagine"))
            self.assertEqual(karaoke_guides.proper_names("John Lennon", "Imagine"), ("John Lennon", "Imagine"))
            self.assertEqual(karaoke_guides.proper_names("Persona 5", "Break In"), ("Persona 5", "Break In"))

    def test_concert_recordings_are_not_used(self):
        for title in ("Song (Pop Festival, 1984)", "歌曲 演唱會", "歌曲 现场版", "Song Live"):
            self.assertTrue(karaoke_guides.ORIGINAL_SKIP.search(title), title)

    def test_download_is_retried_after_a_passing_refusal(self):
        refused = subprocess.CalledProcessError(1, ["yt-dlp"])
        with tempfile.TemporaryDirectory() as directory, patch.object(karaoke_guides.time, "sleep"):
            folder = Path(directory)
            (folder / "karaoke.webm").touch()
            with patch.object(karaoke_guides.subprocess, "run", side_effect=[refused, refused, None]) as command:
                self.assertEqual(karaoke_guides.download_audio("url", folder, "karaoke"), folder / "karaoke.webm")
            self.assertEqual(command.call_count, 3)
            with patch.object(karaoke_guides.subprocess, "run", side_effect=refused) as command:
                with self.assertRaises(subprocess.CalledProcessError):
                    karaoke_guides.download_audio("url", folder, "karaoke")
            self.assertEqual(command.call_count, 1 + len(karaoke_guides.DOWNLOAD_PAUSES))


if __name__ == "__main__":
    unittest.main()
