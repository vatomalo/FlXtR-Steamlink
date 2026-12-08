package org.flxtr.android;

import android.content.Context;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.text.TextUtils;
import android.view.Gravity;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.util.Calendar;
import java.util.Locale;

/** The blue Now Playing banner of the Steam Link player: series, episode, end time. */
final class PlaybackBanner {
    static final long SHOW_MS=8000;

    static String series(CatalogItem item,String known){
        if(item==null)return "";
        if(!item.seriesTitle.isEmpty())return item.seriesTitle;
        if(item.kind.equals("episode")||item.kind.equals("kiss-episode"))return known==null?"":known;
        return "";
    }
    static String episode(CatalogItem item,String fallback){
        if(item==null)return fallback==null||fallback.isEmpty()?"Video":fallback;
        if(item.kind.equals("episode")&&item.season>0&&item.episode>0)
            return String.format(Locale.ROOT,"S%d E%d - %s",item.season,item.episode,item.title);
        return item.title;
    }
    /* Same wording as the Steam Link: half a minute of rounding on the clock. */
    static String detail(long nowMs,long remainingMs,boolean paused){
        if(paused)return "Paused";
        if(remainingMs<=0||remainingMs>86400000L)return "";
        Calendar finish=Calendar.getInstance();
        finish.setTimeInMillis(nowMs+remainingMs+30000);
        long minutes=(remainingMs+59999)/60000;
        return String.format(Locale.ROOT,"Ends about %02d:%02d  /  %d min left",
            finish.get(Calendar.HOUR_OF_DAY),finish.get(Calendar.MINUTE),minutes);
    }

    final LinearLayout view;
    private final TextView seriesLine,episodeLine,detailLine;

    PlaybackBanner(Context context,float density){
        view=new LinearLayout(context);
        view.setOrientation(LinearLayout.VERTICAL);
        int pad=Math.round(12*density);
        view.setPadding(Math.round(16*density),pad,Math.round(16*density),pad);
        GradientDrawable panel=new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
            new int[]{Color.argb(245,20,42,110),Color.argb(245,9,20,66)});
        panel.setCornerRadius(4*density);
        panel.setStroke(Math.max(1,Math.round(2*density)),Color.rgb(226,239,255));
        view.setBackground(panel);
        seriesLine=line(context,18,true,Color.WHITE);
        episodeLine=line(context,15,false,Color.rgb(213,234,255));
        detailLine=line(context,13,false,Color.rgb(213,234,255));
        view.addView(seriesLine);view.addView(episodeLine);view.addView(detailLine);
        view.setVisibility(android.view.View.GONE);
    }
    private static TextView line(Context context,int size,boolean bold,int color){
        TextView text=new TextView(context);
        text.setTextSize(size);text.setTextColor(color);text.setSingleLine(true);
        text.setEllipsize(TextUtils.TruncateAt.END);
        if(bold)text.setTypeface(text.getTypeface(),android.graphics.Typeface.BOLD);
        return text;
    }
    FrameLayout.LayoutParams layout(float density){
        FrameLayout.LayoutParams params=new FrameLayout.LayoutParams(-2,-2,Gravity.BOTTOM|Gravity.START);
        params.leftMargin=Math.round(24*density);
        params.bottomMargin=Math.round(24*density);
        return params;
    }
    void update(String series,String episode,String detail,int maxWidth){
        view.setMinimumWidth(Math.min(maxWidth,Math.round(320*view.getResources().getDisplayMetrics().density)));
        seriesLine.setMaxWidth(maxWidth);episodeLine.setMaxWidth(maxWidth);detailLine.setMaxWidth(maxWidth);
        seriesLine.setVisibility(series.isEmpty()?android.view.View.GONE:android.view.View.VISIBLE);
        seriesLine.setText(series);
        episodeLine.setText(episode);
        /* Without a series, the episode or film is the headline. */
        episodeLine.setTextColor(series.isEmpty()?Color.WHITE:Color.rgb(213,234,255));
        episodeLine.setTextSize(series.isEmpty()?18:15);
        episodeLine.setTypeface(null,series.isEmpty()?android.graphics.Typeface.BOLD:android.graphics.Typeface.NORMAL);
        detailLine.setVisibility(detail.isEmpty()?android.view.View.GONE:android.view.View.VISIBLE);
        detailLine.setText(detail);
    }
}
