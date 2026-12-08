package org.flxtr.android;

import android.content.Context;
import java.util.concurrent.ConcurrentHashMap;

/** TMDB episode rows carry only the episode name; the show name is kept here. */
final class SeriesNames {
    private static final String PREFS="series-names";
    private static final ConcurrentHashMap<Integer,String> seen=new ConcurrentHashMap<>();
    private SeriesNames(){}
    /* Catalogue pages list many shows: keep them in memory only. */
    static void seen(int id,String name){
        if(id>0&&name!=null&&!name.isEmpty()&&!name.equals("Untitled")&&seen.size()<5000)seen.put(id,name);
    }
    static void remember(Context context,int id,String name){
        if(id<1||name==null||name.isEmpty())return;
        seen(id,name);
        if(!name.equals(lookup(context,id)))
            context.getSharedPreferences(PREFS,Context.MODE_PRIVATE).edit().putString("tv-"+id,name).apply();
    }
    static String lookup(Context context,int id){
        String saved=context==null?null:context.getSharedPreferences(PREFS,Context.MODE_PRIVATE).getString("tv-"+id,null);
        if(saved!=null)return saved;
        String known=seen.get(id);
        return known==null?"":known;
    }
}
