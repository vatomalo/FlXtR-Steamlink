import json
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import karaoke_guides


class KaraokeGuidesTest(unittest.TestCase):
    def test_chinese_karaoke_label_is_removed_from_search_terms(self):
        self.assertEqual(karaoke_guides.song_from_title("歌手 － 歌曲 卡拉ＯＫ版"), ("歌手", "歌曲"))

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


if __name__ == "__main__":
    unittest.main()
