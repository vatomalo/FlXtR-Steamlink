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
                patch.object(karaoke_guides, "align", return_value=Mapping()),
                patch.object(karaoke_guides, "separate_vocals"),
                patch.object(karaoke_guides, "generated_chart", return_value=(chart, "en")) as generate,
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


if __name__ == "__main__":
    unittest.main()
