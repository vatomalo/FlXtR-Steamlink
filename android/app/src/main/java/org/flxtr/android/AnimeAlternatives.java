package org.flxtr.android;

import org.json.JSONArray;
import org.json.JSONObject;
import org.jsoup.Jsoup;
import org.jsoup.nodes.Element;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** The same fallback providers and title/episode matching as the Steam Link. */
final class AnimeAlternatives {
    private static final String NINE="https://9anime.or.at";
    private static final String KAI="https://animekai.be";
    private static final String HIANIME="https://hianimes.se";
    private static final String HIANIME_API="https://animehot.cc/api";
    private static final String ZOKO="https://zokoanime.video";
    private static final Pattern ZOKO_PAYLOAD=Pattern.compile("window\\.__P=\"([A-Za-z0-9_+/=-]{1,8192})\"");

    private AnimeAlternatives(){}

    static StreamProtocol.Stream resolve(CatalogItem item,int provider,StreamResolver.Request request) throws Exception {
        if(item.episode<1||item.title.matches("(?i).*\\bepisode\\s+[0-9]+\\.[0-9]*[1-9][0-9]*"))
            throw new IOException("Unsupported anime episode number");
        String title=KissAnime.originalSeriesTitle(item,request);
        if(title.isEmpty()||title.length()>160)throw new IOException("Unsupported anime title");
        switch(provider){
            case 0:return nineAnime(title,item.episode,request);
            case 1:return animeKai(title,item.episode,request);
            case 2:return hiAnime(title,item.episode,request);
            default:throw new IOException("Anime servers exhausted");
        }
    }
    static String titleKey(String title){
        StringBuilder key=new StringBuilder();
        title.toLowerCase(Locale.ROOT).codePoints().filter(Character::isLetterOrDigit).forEach(key::appendCodePoint);
        return key.toString();
    }
    private static String requireUnique(Set<String> matches) throws IOException {
        if(matches.size()!=1)throw new IOException("No unique matching anime title on this provider");
        return matches.iterator().next();
    }
    static String nineShow(String html,String title) throws IOException {
        Set<String> matches=new LinkedHashSet<>();
        String wanted=titleKey(title);
        for(Element card:Jsoup.parse(html,NINE).select(".film_list-wrap .flw-item[data-id]")){
            Element link=card.selectFirst("h3.film-name a[title][href]");
            String id=card.attr("data-id");
            if(link!=null&&id.matches("[1-9][0-9]{0,9}")&&link.absUrl("href").startsWith(NINE+"/anime/")&&
               !wanted.isEmpty()&&wanted.equals(titleKey(link.attr("title"))))matches.add(id);
        }
        return requireUnique(matches);
    }
    static String nineEpisode(String html,int episode) throws IOException {
        Set<String> matches=new LinkedHashSet<>();
        for(Element row:Jsoup.parseBodyFragment(html).select("a.ep-item[data-number][data-id]")){
            String id=row.attr("data-id");
            if(row.attr("data-number").equals(Integer.toString(episode))&&id.matches("[1-9][0-9]{0,9}"))matches.add(id);
        }
        return requireUnique(matches);
    }
    private static StreamProtocol.Stream nineAnime(String title,int episode,StreamResolver.Request request) throws Exception {
        String search=MediaHttp.text(NINE+"/?s="+MediaHttp.encode(title),request);
        String series=nineShow(search,title);
        JSONObject episodes=json(NINE+"/wp-json/9animetv/v1/episodes/"+series+"?active=0",NINE+"/",request);
        String id=nineEpisode(episodes.optString("pages"),episode);
        JSONObject servers=json(NINE+"/ajax/episode/servers?id="+id,NINE+"/",request);
        ArrayList<String> embeds=new ArrayList<>();
        for(Element row:Jsoup.parseBodyFragment(servers.optString("html")).select(".server-item[data-type=sub][data-embed]")){
            String value=row.attr("data-embed");
            if(value.length()>2048)continue;
            try{embeds.add(new String(KissAnime.decode(value),StandardCharsets.UTF_8));}
            catch(IllegalArgumentException invalid){/* Skip this entry. */}
        }
        return megaSources(embeds,NINE+"/","9Anime",request);
    }
    static String kaiShow(String html,String title) throws IOException {
        Set<String> matches=new LinkedHashSet<>();
        String prefix=KAI+"/watch/",wanted=titleKey(title);
        for(Element link:Jsoup.parse(html,KAI).select(".aitem-wrapper .aitem a.title[title][href]")){
            String href=link.absUrl("href");
            if(!href.startsWith(prefix)||wanted.isEmpty()||!wanted.equals(titleKey(link.attr("title"))))continue;
            String slug=href.substring(prefix.length());
            if(slug.matches("[a-z0-9-]{1,64}"))matches.add(slug);
        }
        return requireUnique(matches);
    }
    private static StreamProtocol.Stream animeKai(String title,int episode,StreamResolver.Request request) throws Exception {
        String search=MediaHttp.text(KAI+"/browse?keyword="+MediaHttp.encode(title),request);
        String base=KAI+"/watch/"+kaiShow(search,title);
        JSONObject root=json(base+"/ep/"+episode+"/sources",base+"/ep-"+episode,request);
        if(root.getJSONObject("episode").optInt("number")!=episode)throw new IOException("AnimeKai episode mismatch");
        JSONArray rows=root.getJSONObject("sources").optJSONArray("sub");
        ArrayList<String> embeds=new ArrayList<>();
        for(int i=0;rows!=null&&i<Math.min(rows.length(),12);i++){
            JSONObject row=rows.optJSONObject(i);
            if(row!=null)embeds.add(row.optString("source_url"));
        }
        return megaSources(embeds,base+"/ep-"+episode,"AnimeKai",request);
    }
    private static StreamProtocol.Stream megaSources(List<String> embeds,String referer,String provider,StreamResolver.Request request) throws Exception {
        for(String embed:embeds){
            if(!embed.startsWith("https://megaplay.buzz/"))continue;
            try{
                StreamProtocol.Stream result=KissAnime.megaEmbed(embed,referer,provider,request);
                StreamResolver.probe(result,request);
                return result;
            }catch(Exception failure){request.check();}
        }
        throw new IOException(provider+" returned no playable subtitled stream");
    }
    private static String slug(JSONObject item){
        String value=item.optString("slug");
        JSONArray aliases=item.optJSONArray("slugs");
        if(value.isEmpty()&&aliases!=null)value=aliases.optString(0);
        return value.length()<=200&&!value.matches(".*[\\p{Cntrl}].*")?value:"";
    }
    static String hiShow(JSONArray rows,String title) throws IOException {
        Set<String> matches=new LinkedHashSet<>();
        String wanted=titleKey(title);
        for(int i=0;i<Math.min(rows.length(),500);i++){
            JSONObject row=rows.optJSONObject(i);
            if(row==null||wanted.isEmpty()||!wanted.equals(titleKey(row.optString("title"))))continue;
            String value=slug(row);
            if(!value.isEmpty())matches.add(value);
        }
        return requireUnique(matches);
    }
    private static StreamProtocol.Stream hiAnime(String title,int episode,StreamResolver.Request request) throws Exception {
        JSONArray matches=new JSONArray(MediaHttp.postJson(HIANIME_API+"/search",StreamProtocol.browserHeaders(HIANIME+"/"),
            new JSONObject().put("title",title).toString(),2*1024*1024,request));
        JSONObject show=json(HIANIME_API+"/anime/"+MediaHttp.encode(hiShow(matches,title)),HIANIME+"/",request);
        String key=show.getJSONObject("anime").optString("_id");
        if(!key.matches("[0-9a-f]{24}"))throw new IOException("Invalid HiAnime series identity");
        JSONArray episodes=json(HIANIME_API+"/episodes/"+key+"?start="+episode+"&end="+episode,HIANIME+"/",request).getJSONArray("episodes");
        String selected="";
        for(int i=0;i<episodes.length();i++){
            JSONObject row=episodes.optJSONObject(i);
            if(row!=null&&row.optInt("episodeNumber")==episode){
                selected=slug(row);
                if(!selected.isEmpty())break;
            }
        }
        if(selected.isEmpty())throw new IOException("HiAnime episode unavailable");
        JSONObject item=json(HIANIME_API+"/episode/"+MediaHttp.encode(selected),HIANIME+"/",request).getJSONObject("episode");
        if(item.optInt("episodeNumber")!=episode)throw new IOException("HiAnime episode mismatch");
        JSONArray links=item.getJSONObject("link").optJSONArray("sub");
        for(int i=0;links!=null&&i<Math.min(links.length(),12);i++){
            String embed=links.optString(i);
            if(!embed.startsWith(ZOKO+"/stream/")||!CatalogItem.validStream(embed))continue;
            try{
                StreamProtocol.Stream stream=zokoStream(MediaHttp.text(embed,StreamProtocol.browserHeaders(HIANIME+"/"),2*1024*1024,request));
                stream.headers.clear();stream.headers.putAll(StreamProtocol.browserHeaders(ZOKO+"/"));
                stream.headers.put("Origin",ZOKO);
                StreamResolver.probe(stream,request);
                return stream;
            }catch(Exception failure){request.check();}
        }
        throw new IOException("HiAnime returned no playable subtitled stream");
    }
    static String zokoSource(String html) throws Exception {return zokoStream(html).url;}
    /* The player config lists caption files beside the video: keep them. */
    static StreamProtocol.Stream zokoStream(String html) throws Exception {
        Matcher match=ZOKO_PAYLOAD.matcher(html);
        if(!match.find())throw new IOException("Missing HiAnime embed payload");
        byte[] key="otaku-embed-v1".getBytes(StandardCharsets.UTF_8),payload=KissAnime.decode(match.group(1));
        for(int i=0;i<payload.length;i++)payload[i]^=key[i%key.length];
        JSONObject config=new JSONObject(new String(payload,StandardCharsets.UTF_8));
        String source=config.optString("src");
        if(!CatalogItem.validStream(source))throw new IOException("Invalid HiAnime stream");
        StreamProtocol.Stream stream=new StreamProtocol.Stream(source,"HiAnime");
        MediaCaptions.read(config,stream);
        return stream;
    }
    private static JSONObject json(String url,String referer,StreamResolver.Request request) throws Exception {
        return new JSONObject(MediaHttp.text(url,StreamProtocol.browserHeaders(referer),2*1024*1024,request));
    }
}
