package org.flxtr.android;

import org.json.JSONArray;
import org.junit.Test;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.*;
import static org.junit.Assert.*;

public class ProviderParityTest {
    @Test public void animeTitleSurvivesEpisodeCache() throws Exception {
        CatalogPage page=KissAnime.episodesHtml("<h1 class=entry-title>Example Show</h1>"
            +"<a class=ep-item data-number=2 data-id=44></a>",9,1);
        CatalogItem episode=CatalogItem.saved(page.items.get(0).json());
        assertEquals("Example Show",episode.seriesTitle);
        assertEquals(2,episode.episode);
        assertEquals("Example Show",KissAnime.originalSeriesTitle(episode,new StreamResolver.Request()));
    }

    @Test public void alternativeParsersRequireTheExactShowAndEpisode() throws Exception {
        String nine="<div class=film_list-wrap><div class=flw-item data-id=12>"
            +"<h3 class=film-name><a title='Example: Show!' href='/anime/example'>Show</a></h3></div>"
            +"<div class=flw-item data-id=13><h3 class=film-name>"
            +"<a title='Example Show Season 2' href='/anime/example2'>Other</a></h3></div></div>";
        assertEquals("12",AnimeAlternatives.nineShow(nine,"Example Show"));
        assertEquals("44",AnimeAlternatives.nineEpisode(
            "<a class=ep-item data-number=2.5 data-id=43></a><a class=ep-item data-number=2 data-id=44></a>",2));
        String kai="<div class=aitem-wrapper><div class=aitem>"
            +"<a class=title title='Example Show' href='/watch/example-1'>Show</a></div></div>";
        assertEquals("example-1",AnimeAlternatives.kaiShow(kai,"Example Show"));
        JSONArray hi=new JSONArray("[{\"title\":\"Example Show\",\"slugs\":[\"example\"]}]");
        assertEquals("example",AnimeAlternatives.hiShow(hi,"Example Show"));
    }

    @Test(expected=IOException.class)
    public void ambiguousAnimeNamesAreRejected() throws Exception {
        AnimeAlternatives.hiShow(new JSONArray("[{\"title\":\"Example Show\",\"slug\":\"one\"},"
            +"{\"title\":\"Example Show!\",\"slug\":\"two\"}]"),"Example Show");
    }

    @Test public void animeResolverContinuesPastTheOriginalTwoSources() throws Exception {
        ArrayList<Integer> visited=new ArrayList<>();
        StreamResolver.ExtraBackend saved=StreamResolver.extraBackend;
        StreamResolver.extraBackend=(item,attempt,request,progress)->{
            visited.add(attempt);
            if(attempt<4)throw new IOException("Unavailable fixture source");
            StreamProtocol.Stream result=new StreamProtocol.Stream("https://example.test/stream.m3u8","HiAnime");
            result.offlineId="fixture";
            return result;
        };
        try{
            CatalogItem episode=new CatalogItem("kiss-episode",44,9,2,"Episode 2","","","");
            assertEquals("HiAnime",new StreamResolver.Session(episode).next(new StreamResolver.Request(),message->{}).server);
            assertEquals(Arrays.asList(0,1,2,3,4),visited);
        }finally{StreamResolver.extraBackend=saved;}
    }

    @Test public void hiAnimeKeepsTheCaptionsListedBesideTheVideo() throws Exception {
        StreamProtocol.Stream stream=AnimeAlternatives.zokoStream("<script>window.__P=\"FFYSGRYPX08KERBdBQtAWwQTFEAVAQdLEEgFRUAZABgBSBdDD1YRFVQdTQcUCQFEEQEHFkYXLUpNGAAFEg9fTwcLRgFUXQ4WBAdXF0coDAIIRAVZTVhDDxBLBBgOEUYXAkMaEU1JBl8GT1hHDFkCQRxOTkQQVQQAEgkBAwJUHABOGABPFkIHC0pbAkVNCTwW\";</script>");
        assertEquals("https://example.test/master.m3u8",stream.url);
        assertEquals(1,stream.subtitles.size());
        assertEquals("en",stream.subtitles.get(0).language);
        assertEquals("https://example.test/subs/en.vtt",stream.subtitles.get(0).url);
    }

    @Test public void tvAndMovieLookupKeepNativeOrderAndCompatibleVariants() {
        assertEquals(Arrays.asList("echo","alpha","delta","fmovies","sflix"),
            StreamResolver.orderedServers(Arrays.asList("alpha","delta","echo","fmovies","alpha")));
        String master="#EXTM3U\n#EXT-X-STREAM-INF:RESOLUTION=1920x1080,CODECS=\"hvc1\"\nhevc\n"
            +"#EXT-X-STREAM-INF:RESOLUTION=3840x2160,CODECS=\"avc1\"\nlarge\n"
            +"#EXT-X-STREAM-INF:RESOLUTION=1920x1080,CODECS=\"avc1\"\n1080\n"
            +"#EXT-X-STREAM-INF:RESOLUTION=1280x720,CODECS=\"avc1\"\n720\n";
        assertEquals(Arrays.asList("1080","720"),StreamResolver.hlsEntries(master));
        assertEquals("Mozilla/5.0",StreamProtocol.browserHeaders("https://videm.buzz/").get("User-Agent"));
        assertFalse(StreamResolver.mediaPrefix("GIF89a".getBytes(StandardCharsets.US_ASCII),6,"application/octet-stream"));
    }
}
