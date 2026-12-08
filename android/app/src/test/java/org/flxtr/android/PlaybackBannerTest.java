package org.flxtr.android;

import org.junit.Test;
import java.util.Calendar;
import static org.junit.Assert.*;

public class PlaybackBannerTest {
    @Test public void episodesShowTheirSeriesAbove() {
        CatalogItem tv=new CatalogItem("episode",1396,1,3,"...And the Bag's in the River","S01 E03","","");
        assertEquals("Breaking Bad",PlaybackBanner.series(tv,"Breaking Bad"));
        assertEquals("S1 E3 - ...And the Bag's in the River",PlaybackBanner.episode(tv,"x"));
        assertEquals("",PlaybackBanner.series(tv,""));
        CatalogItem anime=new CatalogItem("kiss-episode",44,9,5,"Episode 5","","","","","Frieren");
        assertEquals("Frieren",PlaybackBanner.series(anime,""));
        assertEquals("Episode 5",PlaybackBanner.episode(anime,"x"));
    }

    @Test public void filmsKeepOneHeadline() {
        CatalogItem movie=new CatalogItem("movie",949,0,0,"Heat","1995","","");
        assertEquals("",PlaybackBanner.series(movie,"Ignored"));
        assertEquals("Heat",PlaybackBanner.episode(movie,"x"));
        assertEquals("Direct link",PlaybackBanner.episode(null,"Direct link"));
    }

    @Test public void endTimeMatchesTheSteamLink() {
        Calendar now=Calendar.getInstance();
        now.set(2026,Calendar.DECEMBER,8,21,0,0);
        now.set(Calendar.MILLISECOND,0);
        assertEquals("Ends about 21:38  /  38 min left",PlaybackBanner.detail(now.getTimeInMillis(),37*60000L+40000,false));
        assertEquals("Paused",PlaybackBanner.detail(now.getTimeInMillis(),60000,true));
        assertEquals("",PlaybackBanner.detail(now.getTimeInMillis(),0,false));
    }
}
