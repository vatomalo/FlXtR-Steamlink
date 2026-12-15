import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import contextlib
import io
import sys
from types import SimpleNamespace

spec = importlib.util.spec_from_file_location('music', Path(__file__).resolve().parents[1] / 'tools/music.py')
music = importlib.util.module_from_spec(spec)
spec.loader.exec_module(music)

class MusicTest(unittest.TestCase):
    def test_guest_karaoke_search_keeps_multilingual_titles_and_unique_videos(self):
        entries = [{'id': 'abcdefghijk', 'title': '歌曲\t伴奏'},
                   {'id': 'abcdefghijk', 'title': 'Duplicate'},
                   {'id': 'lmnopqrstuv', 'title': 'Live', 'is_live': True}]
        class Client:
            def extract_info(self, query, download):
                assert query == 'ytsearch12:歌曲 karaoke lyrics' and not download
                return {'entries': entries}
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)):
            with patch.object(music, 'youtube_client', return_value=contextlib.nullcontext(Client())):
                with contextlib.redirect_stdout(io.StringIO()) as output:
                    music.run(['guest-karaoke', '歌曲'])
        self.assertEqual(output.getvalue(), 'abcdefghijk\t歌曲 伴奏\n')

    def test_saved_library_tracks_are_links(self):
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)), patch.object(music.os, 'walk', return_value=[]):
            (Path(root) / 'saved.tsv').write_text('video\tabcdefghijk\tMy saved song\tArtist\n')
            self.assertEqual(music.library_rows(), [('video', 'abcdefghijk', 'My saved song', 'Saved / Artist')])
            self.assertEqual(list(Path(root).iterdir()), [Path(root) / 'saved.tsv'])

    def test_discovery_skips_recent_tracks(self):
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)), patch.object(music, 'search', return_value=[('video', 'abcdefghijk', 'Heard', 'Artist'), ('video', 'lmnopqrstuv', 'New', 'Artist')]):
            music.remember(('video', 'abcdefghijk', 'Heard', 'Artist'))
            with contextlib.redirect_stdout(io.StringIO()) as out:
                music.run(['discover', 'rock'])
            self.assertNotIn('Heard', out.getvalue())
            self.assertIn('New', out.getvalue())

    def test_current_song_discovery_skips_played_and_rejects_invalid_id(self):
        class FakeYdl:
            def __enter__(self): return self
            def __exit__(self, *args): return False
            def extract_info(self, url, download=False):
                self.url = url
                return {'entries': [
                    {'id': 'abcdefghijk', 'title': 'Current', 'channel': 'Artist'},
                    {'id': 'lmnopqrstuv', 'title': 'Related song', 'channel': 'Another artist'},
                    {'id': 'lmnopqrstuv', 'title': 'Duplicate', 'channel': 'Another artist'}]}
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)):
            with patch.object(music, 'youtube_client', return_value=FakeYdl()):
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    music.run(['discover-current', 'abcdefghijk'])
                self.assertIn('Related song', out.getvalue())
                self.assertNotIn('Current', out.getvalue())
                self.assertEqual(out.getvalue().count('lmnopqrstuv'), 1)
            with self.assertRaises(ValueError):
                music.discover_current('not-a-valid-video-id')

    def test_blank_search_is_rejected(self):
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)):
            with self.assertRaisesRegex(ValueError, 'Enter a song'):
                music.run(['search', '   '])

    def test_mtv_genre_radio_excludes_recent_tracks(self):
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)):
            music.remember(('video', 'abcdefghijk', 'Played', 'Artist'))
            with patch.object(music, 'search', return_value=[
                    ('video', 'abcdefghijk', 'Played', 'Artist'),
                    ('video', 'lmnopqrstuv', 'Radio track', 'Another'),
                    ('video', 'lmnopqrstuv', 'Duplicate', 'Another')]):
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    music.run(['radio', 'official city pop music videos'])
                self.assertIn('Radio track', out.getvalue())
                self.assertNotIn('Played', out.getvalue())
                self.assertEqual(out.getvalue().count('lmnopqrstuv'), 1)

    def test_mtv_genre_radio_requires_query(self):
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)):
            with self.assertRaisesRegex(ValueError, 'configured MTV genre'):
                music.radio_tracks('  ')

    def test_recents_persist_deduplicate_and_bound(self):
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)):
            for i in range(60):
                music.remember(('video', str(i), 'Song ' + str(i), 'Artist'))
            music.remember(('video', '40', 'Updated title', 'Artist'))
            rows = music.recent_rows()
            self.assertEqual(len(rows), 50)
            self.assertEqual(rows[0], ('video', '40', 'Updated title', 'Artist'))
            self.assertEqual(sum(row[1] == '40' for row in rows), 1)
            self.assertFalse((Path(root) / 'recents.tsv.next').exists())

    def test_local_library_and_replay_without_network(self):
        import os
        with tempfile.TemporaryDirectory() as root:
            old = Path.cwd()
            try:
                os.chdir(root)
                cache = Path(root) / 'music-cache'
                cache.mkdir()
                Path('music').mkdir()
                song = Path('music/A song.mp3')
                song.write_bytes(b'audio')
                Path('music/ignore.txt').write_text('not music')
                with patch.object(music, 'CACHE', cache), patch.object(music.Path, 'home', return_value=Path(root)), patch.object(music, 'youtube_client', side_effect=AssertionError('network')):
                    rows = [row for row in music.library_rows() if row[1] == str(song.resolve())]
                    self.assertEqual(len(rows), 1)
                    music.resolve('local', rows[0][1])
                    self.assertEqual((cache / 'stream.txt').read_text().splitlines()[0], str(song.resolve()))
                    self.assertEqual(music.recent_rows()[0][0], 'local')
                    song.unlink()
                    with self.assertRaises(ValueError):
                        music.resolve('local', rows[0][1])
            finally:
                os.chdir(old)

    def test_playlist_metadata_only(self):
        data = {'props': {'pageProps': {'state': {'data': {'entity': {'trackList': [
            {'title': 'Song\nTitle', 'subtitle': 'Artist', 'audioPreview': {'url': 'must-not-play'}}
        ]}}}}}}
        rows = music.spotify_rows('<script id="__NEXT_DATA__">' + json.dumps(data) + '</script>')
        self.assertEqual(rows, [('query', 'Artist Song Title', 'Song Title', 'Artist')])

    def test_only_public_playlist_urls(self):
        good = 'https://open.spotify.com/playlist/37i9dQZF1DXcBWIGoYBM5M?si=abc'
        self.assertEqual(music.spotify_id(good), '37i9dQZF1DXcBWIGoYBM5M')
        for url in ['http://open.spotify.com/playlist/abc', 'https://open.spotify.com.evil/playlist/37i9dQZF1DXcBWIGoYBM5M', 'file:///etc/passwd']:
            self.assertIsNone(music.spotify_id(url))

    def test_cache_and_tsv_are_bounded(self):
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)), patch.object(music, 'search', return_value=[('video', 'abcdefghijk', 'Title\tInjection', 'Artist')]) as search:
            for query in ['one', 'two', 'three', 'four', 'four']:
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    music.run(['search', query])
                self.assertEqual(len(out.getvalue().strip().split('\t')), 4)
            self.assertEqual(search.call_count, 4)
            self.assertEqual(len(list(Path(root).glob('*.json'))), 3)

    def test_youtube_phone_share_links(self):
        expected='https://www.youtube.com/watch?v=abcdefghijk'
        for value in ['https://youtu.be/abcdefghijk?si=shared',
                      'https://www.youtube.com/watch?si=shared&v=abcdefghijk&t=30',
                      'https://music.youtube.com/watch?v=abcdefghijk&si=shared',
                      'https://www.youtube.com/shorts/abcdefghijk?feature=share']:
            self.assertEqual(music.youtube_address(value), expected)
        self.assertEqual(music.youtube_address(expected+'&list=PLtest&si=shared'), expected+'&list=PLtest')
        for value in ['https://youtube.com.evil/watch?v=abcdefghijk',
                      'https://user@youtube.com/watch?v=abcdefghijk',
                      'https://youtube.com:443/watch?v=abcdefghijk',
                      'file:///etc/passwd']:
            self.assertIsNone(music.youtube_address(value))

    def test_recommendations_skip_history_and_invalid_ids(self):
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)):
            (music.CACHE/'history.txt').write_text(json.dumps(['abcdefghijk', 'lmnopqrstuv']))
            from unittest.mock import MagicMock
            client = MagicMock()
            client.__enter__.return_value.extract_info.return_value = {'entries': iter([
                None, {'id':'invalid'}, {'id':'abcdefghijk'}, {'id':'lmnopqrstuv'}, {'id':'12345678901'}])}
            with patch.object(music, 'youtube_client', return_value=client), patch.object(music, 'resolve') as resolve:
                music.run(['next'])
                resolve.assert_called_once_with('video', '12345678901')
                query=client.__enter__.return_value.extract_info.call_args.args[0]
                self.assertEqual(query, 'https://www.youtube.com/watch?v=lmnopqrstuv&list=RDlmnopqrstuv')

    def test_resolve_records_bounded_history_and_signed_stream(self):
        from unittest.mock import MagicMock
        client=MagicMock()
        client.__enter__.return_value.extract_info.return_value={
            'id':'abcdefghijk','url':'https://example.test/audio?'+'x'*12000,'title':'Test song'}
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)), patch.object(music, 'youtube_client', return_value=client):
            (music.CACHE/'history.txt').write_text(json.dumps(['12345678901']*60))
            music.run(['resolve','video','abcdefghijk'])
            history=json.loads((music.CACHE/'history.txt').read_text())
            self.assertEqual(len(history), 50)
            self.assertEqual(history[-1], 'abcdefghijk')
            self.assertGreater(len((music.CACHE/'stream.txt').read_text()), 12000)

    def test_no_recommendation_stops_instead_of_repeating(self):
        from unittest.mock import MagicMock
        client=MagicMock()
        client.__enter__.return_value.extract_info.return_value={'entries':[{'id':'abcdefghijk'}]*30}
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)), patch.object(music, 'youtube_client', return_value=client):
            (music.CACHE/'history.txt').write_text('["abcdefghijk"]')
            with self.assertRaisesRegex(ValueError, 'No new'):
                music.run(['next'])

    def test_music_video_keeps_separate_audio_and_quality(self):
        from unittest.mock import MagicMock
        client=MagicMock()
        client.__enter__.return_value.extract_info.return_value={
            'id':'abcdefghijk','title':'張三\n月亮代表我的心（伴奏）','duration':200,
            'requested_formats':[
                {'url':'https://example.test/video','vcodec':'avc1','acodec':'none'},
                {'url':'https://example.test/audio','vcodec':'none','acodec':'aac'}]}
        module=SimpleNamespace(YoutubeDL=MagicMock(return_value=client))
        extractors=SimpleNamespace(YoutubeIE=MagicMock(),YoutubeSearchIE=MagicMock(),YoutubeTabIE=MagicMock())
        with tempfile.TemporaryDirectory() as root, patch.object(music,'CACHE',Path(root)), patch.dict(sys.modules,{'yt_dlp':module,'yt_dlp.extractor.youtube':extractors}):
            music.run(['video','https://youtu.be/abcdefghijk?si=share','480'])
            lines=(music.CACHE/'video.txt').read_text().splitlines()
            self.assertEqual(lines[:3],['張三 月亮代表我的心（伴奏）','https://example.test/video','https://example.test/audio'])
            self.assertIn('height<=480',module.YoutubeDL.call_args.args[0]['format'])
            self.assertEqual(lines[4],'https://www.youtube.com/watch?v=abcdefghijk')
            with self.assertRaisesRegex(ValueError,'quality'):
                music.run(['video','https://youtu.be/abcdefghijk','999'])

    def test_video_cache_replay_expiry_and_complete_split_download(self):
        from io import BytesIO

        class Response(BytesIO):
            status = 200
            headers = {'Content-Length': '4'}

            def geturl(self):
                return 'https://example.test/media'

        page = 'https://www.youtube.com/watch?v=abcdefghijk'
        key = music.video_cache_key(page, 720, False)
        lines = ['Clip', 'https://example.test/video', 'https://example.test/audio', 'Agent', page]
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)):
            music.video_cache_store(key, lines)
            music.run(['video', page])  # No extractor needed on a hit.
            self.assertEqual((music.CACHE / 'video.txt').read_text().splitlines(), lines)
            with patch.object(music.time, 'time', return_value=music.time.time() + 901):
                self.assertIsNone(music.video_cache_read(key, True))
            with patch.object(music.urllib.request, 'urlopen', side_effect=[Response(b'1234'), Response(b'12')]):
                self.assertEqual(music.video_cache_store(key, lines, warm=True), lines)
                self.assertFalse(list((music.CACHE / 'video-media').glob('download-*')))
                self.assertFalse(list((music.CACHE / 'video-media').glob('*.mp4')))
            with patch.object(music.urllib.request, 'urlopen', side_effect=[Response(b'1234'), Response(b'abcd')]):
                local = music.video_cache_store(key, lines, warm=True)
            self.assertEqual(Path(local[1]).read_bytes(), b'1234')
            self.assertEqual(Path(local[2]).read_bytes(), b'abcd')
            self.assertEqual(music.video_cache_read(key, False), local)

    def test_mtv_skips_recent_long_and_live_entries(self):
        from unittest.mock import MagicMock
        client=MagicMock()
        client.__enter__.return_value.extract_info.side_effect=[
            {'entries':[{'id':'abcdefghijk','duration':200},
                        {'id':'12345678901','duration':7200},
                        {'id':'live1234567','is_live':True},
                        {'id':'lmnopqrstuv','duration':180}]},
            {'id':'lmnopqrstuv','title':'New clip','duration':180,
             'vcodec':'avc1','acodec':'aac','url':'https://example.test/video'}]
        module=SimpleNamespace(YoutubeDL=MagicMock(return_value=client))
        extractors=SimpleNamespace(YoutubeIE=MagicMock(),YoutubeSearchIE=MagicMock(),YoutubeTabIE=MagicMock())
        with tempfile.TemporaryDirectory() as root, patch.object(music,'CACHE',Path(root)), patch.dict(sys.modules,{'yt_dlp':module,'yt_dlp.extractor.youtube':extractors}):
            (music.CACHE/'video-history.txt').write_text('["abcdefghijk"]')
            music.run(['tv-video','rock music videos'])
            self.assertEqual(client.__enter__.return_value.extract_info.call_args.args[0],'https://www.youtube.com/watch?v=lmnopqrstuv')
            self.assertEqual(json.loads((music.CACHE/'video-history.txt').read_text()),['abcdefghijk','lmnopqrstuv'])

    def test_music_video_rejects_local_or_injected_stream_addresses(self):
        from unittest.mock import MagicMock
        client=MagicMock()
        module=SimpleNamespace(YoutubeDL=MagicMock(return_value=client))
        extractors=SimpleNamespace(YoutubeIE=MagicMock(),YoutubeSearchIE=MagicMock(),YoutubeTabIE=MagicMock())
        with tempfile.TemporaryDirectory() as root, patch.object(music,'CACHE',Path(root)), patch.dict(sys.modules,{'yt_dlp':module,'yt_dlp.extractor.youtube':extractors}):
            for bad in ['file:///etc/passwd','https://example.test/video\nInjected','https://example.test/'+'x'*2100]:
                client.__enter__.return_value.extract_info.return_value={'id':'abcdefghijk','vcodec':'avc1','url':bad}
                with self.assertRaisesRegex(ValueError,'address'):
                    music.run(['video','https://youtu.be/abcdefghijk'])
                self.assertFalse((music.CACHE/'video.txt').exists())

    def test_permanent_tv_history_outlives_recent_fifty(self):
        with tempfile.TemporaryDirectory() as root, patch.object(music, 'CACHE', Path(root)/'music-cache'):
            ledger = Path(root)/'tv-play-history.tsv'
            old = 'abcdefghijk'
            fresh = 'lmnopqrstuv'
            rows = [f'1\tstarted\tyoutube\t0\t0\t0\t0\tyoutube:{old}\tOld clip\n']
            rows += [f'1\tstarted\tyoutube\t0\t0\t0\t0\tyoutube:{i:011d}\tOther clip\n' for i in range(100)]
            rows += [f'1\tfailed\tyoutube\t0\t0\t0\t0\tyoutube:{fresh}\tNever started\n']
            ledger.write_text(''.join(rows))
            self.assertEqual(music.unplayed_tv_videos([('video',old),('video',fresh)]), [('video',fresh)])
            # Malformed and torn records cannot hide the following valid row.
            with ledger.open('a') as out:
                out.write('x'*1000+'\n'+'1\tstarted\tyoutube\t0\t0\t0\t0\tyoutube:'+fresh+'\tNew\n')
            self.assertEqual(music.unplayed_tv_videos([('video',fresh)]), [])

    def test_unavailable_playlist_has_clear_error(self):
        with self.assertRaisesRegex(ValueError, 'public playlist'):
            music.spotify_rows('<html>Sign in</html>')

    def test_mtv_reuses_candidates_and_skips_failed_candidate(self):
        from unittest.mock import MagicMock
        client=MagicMock()
        info=lambda ident: dict(id=ident,title='Clip',duration=180,vcodec='avc1',acodec='aac',url='https://example.test/video')
        client.__enter__.return_value.extract_info.side_effect=[
            {'entries':[{'id':key,'duration':180} for key in ('abcdefghijk','lmnopqrstuv','12345678901')]},
            ValueError('Unavailable clip'),info('lmnopqrstuv'),info('12345678901')]
        module=SimpleNamespace(YoutubeDL=MagicMock(return_value=client))
        extractors=SimpleNamespace(YoutubeIE=MagicMock(),YoutubeSearchIE=MagicMock(),YoutubeTabIE=MagicMock())
        with tempfile.TemporaryDirectory() as root, patch.object(music,'CACHE',Path(root)), patch.dict(sys.modules,{'yt_dlp':module,'yt_dlp.extractor.youtube':extractors}):
            music.run(['tv-video','official rock music videos'])
            self.assertIn('abcdefghijk',json.loads((music.CACHE/'video-failures.txt').read_text()))
            music.run(['tv-video','official rock music videos'])
            queries=[call.args[0] for call in client.__enter__.return_value.extract_info.call_args_list]
            self.assertEqual(sum(query.startswith('ytsearch') for query in queries),1)
            self.assertEqual(queries[-1],'https://www.youtube.com/watch?v=12345678901')
            self.assertEqual(json.loads((music.CACHE/'video-history.txt').read_text()),['lmnopqrstuv','12345678901'])

    def test_preview_command_uses_flat_search_and_bounded_avc(self):
        from unittest.mock import MagicMock
        client=MagicMock()
        client.__enter__.return_value.extract_info.side_effect=[
            {'entries':[{'id':'abcdefghijk','duration':180}]},
            {'title':'Trailer','http_headers':{'User-Agent':'Trailer agent'},
             'url':'https://example.test/trailer?return=normal','vcodec':'avc1','height':360}]
        module=SimpleNamespace(YoutubeDL=MagicMock(return_value=client))
        extractors=SimpleNamespace(YoutubeIE=MagicMock(),YoutubeSearchIE=MagicMock(),YoutubeTabIE=MagicMock())
        with tempfile.TemporaryDirectory() as root, patch.object(music,'CACHE',Path(root)), patch.dict(sys.modules,{'yt_dlp':module,'yt_dlp.extractor.youtube':extractors}):
            music.run(['preview','movie','The Matrix'])
            lines=(music.CACHE/'preview.txt').read_text().splitlines()
            self.assertEqual(lines[1],'https://example.test/trailer?return=normal')
            self.assertEqual(lines[2],'Trailer agent')
            options=module.YoutubeDL.call_args.args[0]
            self.assertTrue(options['extract_flat'])
            self.assertIn('height<=360',options['format'])
            self.assertTrue(options['format'].startswith('bestvideo[vcodec^=avc1][height<=144]'))
            self.assertNotIn('720',options['format'])
            music.run(['preview','movie','The Matrix'])
            self.assertEqual(client.__enter__.return_value.extract_info.call_count,2)

if __name__ == '__main__':
    unittest.main()
