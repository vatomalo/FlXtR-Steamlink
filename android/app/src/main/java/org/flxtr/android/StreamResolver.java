package org.flxtr.android;

import org.json.JSONObject;
import org.json.JSONArray;
import java.io.*;
import java.net.URL;
import javax.net.ssl.HttpsURLConnection;
import java.nio.charset.StandardCharsets;
import java.security.SecureRandom;
import java.util.*;
import java.util.regex.*;

final class StreamResolver {
    private static final int ANIME_ATTEMPTS=5;
    private static final String FMOVIES_PLAYER="https://videm.buzz";
    interface Progress {void update(String message);}
    interface ExtraBackend {StreamProtocol.Stream resolve(CatalogItem item,int attempt,Request request,Progress progress) throws Exception;}
    static volatile ExtraBackend extraBackend;
    static final class Request {
        volatile boolean cancelled;
        volatile Runnable onCancel;
        volatile HttpsURLConnection connection;
        final long deadline;
        Request(){this(90);}
        Request(int seconds){deadline=System.nanoTime()+seconds*1_000_000_000L;}
        void cancel(){cancelled=true;HttpsURLConnection active=connection;if(active!=null)active.disconnect();if(onCancel!=null)onCancel.run();}
        void check() throws IOException {if(cancelled||Thread.currentThread().isInterrupted())throw new InterruptedIOException("Cancelled");if(System.nanoTime()>deadline)throw new IOException("Stream lookup timed out");}
    }
    static final class Session {
        private final CatalogItem item;
        private List<String> servers;
        private int next;
        Session(CatalogItem item){this.item=item;}
        StreamProtocol.Stream next(Request request,Progress progress) throws Exception {
            if(!item.kind.equals("movie")&&!item.kind.equals("episode")){
                if(extraBackend==null)throw new IOException("Media backend unavailable");
                boolean continuous=item.kind.equals("mtv-channel")||item.kind.equals("tv-channel");
                int attempts=item.kind.equals("kiss-episode")?ANIME_ATTEMPTS:2;
                for(int tries=0;tries<attempts&&(continuous||next<attempts);tries++){
                    request.check();
                    try{
                        int attempt=next++;
                        StreamProtocol.Stream result=extraBackend.resolve(item,attempt,request,progress);
                        if(result.offlineId==null&&CatalogItem.validStream(result.url)){
                            if(!item.kind.equals("kiss-episode")||attempt<2)probe(result,request);
                            if(result.audioUrl!=null){
                                StreamProtocol.Stream audio=new StreamProtocol.Stream(result.audioUrl,result.server);
                                audio.headers.clear();audio.headers.putAll(result.headers);probe(audio,request);
                            }
                        }
                        result.item=result.item==null?item:result.item;
                        return result;
                    }catch(Exception failure){request.check();}
                }
                throw new IOException("No working media source was found");
            }
            String path=StreamProtocol.path(item);
            if(servers==null){
                progress.update("Finding available servers…");
                try{servers=new ArrayList<>(StreamProtocol.servers(lookup(path,"",request)));}catch(Exception|LinkageError unavailable){request.check();servers=new ArrayList<>();}
                servers=orderedServers(servers);
            }
            while(next<servers.size()){
                request.check();String server=servers.get(next++);progress.update("Opening server "+next+" of "+servers.size()+"…");
                try{StreamProtocol.Stream stream=server.equals("fmovies")||server.equals("sflix")?web(item,server,request):StreamProtocol.stream(lookup(path,server,request),server);probe(stream,request);if(stream.subtitles.isEmpty())discoverCaptions(item,stream,request);request.check();stream.item=item;return stream;}
                catch(Exception|LinkageError unavailable){request.check();/* Try the next provider; never log signed media URLs. */}
            }
            throw new IOException("No playable stream was returned. Please retry or choose another title.");
        }
    }
    static List<String> orderedServers(List<String> discovered){
        ArrayList<String> ordered=new ArrayList<>(new LinkedHashSet<>(discovered));
        ordered.remove("fmovies");ordered.remove("sflix");
        if(ordered.remove("echo"))ordered.add(0,"echo");
        ordered.add("fmovies");ordered.add("sflix");
        return ordered;
    }
    private static void discoverCaptions(CatalogItem item,StreamProtocol.Stream stream,Request request) throws IOException {
        String path=item.kind.equals("movie")?"movie/"+item.id:"tv/"+item.id+"/"+item.season+"/"+item.episode;
        for(int version=2;version>=1&&stream.subtitles.isEmpty();version--){
            request.check();
            try{String raw=MediaHttp.text("https://sub.vdrk.site/v"+version+"/"+path,Collections.emptyMap(),524288,request);JSONObject root=new JSONObject();root.put("tracks",new org.json.JSONArray(raw));MediaCaptions.read(root,stream);}catch(Exception unavailable){request.check();}
        }
    }
    static StreamProtocol.Stream web(CatalogItem item,String provider,Request request) throws Exception {
        return provider.equals("fmovies")?fmovies(item,request):sflix(item,request);
    }
    private static StreamProtocol.Stream sflix(CatalogItem item,Request request) throws Exception {
        String path=item.kind.equals("movie")?"movie/"+item.id:"tv/"+item.id+"/"+item.season+"/"+item.episode;
        String page=webText("https://vidspark.to/"+path,"https://ssflix.pro/",request);
        Matcher asset=Pattern.compile("src=[\\\"']/assets/index-([A-Za-z0-9._-]+)[\\\"']").matcher(page);
        if(!asset.find())throw new IOException("SFlix player asset discovery failed");
        String script=webText("https://vidspark.to/assets/index-"+asset.group(1),"https://vidspark.to/",request);
        Matcher key=Pattern.compile("var\\s+fz=`([0-9A-Fa-f]{16,127})`").matcher(script);if(!key.find())throw new IOException("SFlix player key discovery failed");
        Map<String,String> headers=StreamProtocol.browserHeaders("https://vidspark.to/");headers.put("x-player-key",key.group(1));
        JSONObject root=new JSONObject(MediaHttp.text("https://vidspark.to/api/vidora/v1/"+path,headers,2*1024*1024,request));
        JSONArray sources=root.optJSONArray("sources");if(!root.optBoolean("result")||sources==null||sources.length()==0)throw new IOException("SFlix source API returned no source");
        return webStream(sources.getJSONObject(0),"SFLIX","https://vidspark.to");
    }
    private static StreamProtocol.Stream fmovies(CatalogItem item,Request request) throws Exception {
        String path=item.kind.equals("movie")?"/embed/movie/"+item.id:"/embed/tv/"+item.id+"/"+item.season+"/"+item.episode;
        String embed=FMOVIES_PLAYER+path;
        JSONObject metadata=assignment(webText(embed,"https://www.f-moviess.org/",request),"var Q = ");
        String token=metadata.optString("t","");JSONObject ssr=metadata.optJSONObject("ssr");JSONArray rows=ssr==null?null:ssr.optJSONArray("servers");
        if(token.isEmpty()||rows==null)throw new IOException("FMovies player metadata was incomplete");
        Exception last=null;
        for(int i=0;i<Math.min(2,rows.length());i++){
            String ref=rows.optJSONObject(i)==null?"":rows.optJSONObject(i).optString("ref","");if(ref.isEmpty())continue;
            try{
                String url=FMOVIES_PLAYER+"/api.php?a=play&ref="+MediaHttp.encode(ref)+"&t="+MediaHttp.encode(token);
                JSONObject source=new JSONObject(webText(url,embed,request));
                return webStream(source,"FMOVIES",FMOVIES_PLAYER);
            }catch(Exception failure){request.check();last=failure;}
        }
        throw new IOException("FMovies source API returned no compatible source",last);
    }
    private static String webText(String url,String referer,Request request) throws IOException {
        return MediaHttp.text(url,StreamProtocol.browserHeaders(referer),2*1024*1024,request);
    }
    private static JSONObject assignment(String page,String marker) throws IOException {
        int start=page.indexOf(marker);if(start<0)throw new IOException("FMovies player metadata discovery failed");start+=marker.length();
        int depth=0;char quote=0;boolean escaped=false;
        for(int i=start;i<page.length();i++){
            char value=page.charAt(i);
            if(quote!=0){if(escaped)escaped=false;else if(value=='\\')escaped=true;else if(value==quote)quote=0;continue;}
            if(value=='\"'||value=='\''){quote=value;continue;}if(value=='{')depth++;else if(value=='}'&&--depth==0){try{return new JSONObject(page.substring(start,i+1));}catch(Exception invalid){break;}}
        }
        throw new IOException("FMovies player metadata was invalid");
    }
    private static StreamProtocol.Stream webStream(JSONObject source,String provider,String origin) throws IOException {
        String url=source.optString("url",source.optString("file",""));if(url.startsWith("/")&&!url.startsWith("//"))url=origin+url;
        if(!CatalogItem.validStream(url))throw new IOException(provider+" returned no compatible HTTPS stream");
        StreamProtocol.Stream stream=new StreamProtocol.Stream(url,provider);stream.headers.clear();stream.headers.putAll(StreamProtocol.browserHeaders(origin+"/"));
        MediaCaptions.read(source,stream);return stream;
    }
    private static JSONObject lookup(String path,String server,Request request) throws Exception {
        request.check();
        synchronized(StreamDecoder.LOCK){
            request.check();
            try{
                String key=StreamDecoder.nativeBegin();
                if(key==null||key.length()!=64)throw new IOException("Stream decoder unavailable");
                String marker=flixerMarker(request);
                JSONObject clock=new JSONObject(text(StreamProtocol.BASE+"/api/time",Collections.emptyMap(),request,"Flixer clock request"));
                long time=clock.optLong("timestamp",0);if(time<=0)throw new IOException("Provider clock unavailable");
                String timestamp=Long.toString(time);byte[] random=new byte[16];new SecureRandom().nextBytes(random);
                String nonce=Base64.getEncoder().withoutPadding().encodeToString(random).replace("/","").replace("+","");
                Map<String,String> headers=new HashMap<>();headers.put("Origin","https://flixer.gd");headers.put("Referer","https://flixer.gd/");headers.put("Accept","text/plain");
                headers.put("x-fingerprint-lite",marker);headers.put("X-Api-Key",key);headers.put("X-Request-Timestamp",timestamp);headers.put("X-Request-Nonce",nonce);
                headers.put("X-Request-Signature",StreamProtocol.signature(key,timestamp,nonce,path));headers.put("X-Client-Fingerprint",StreamProtocol.fingerprint());
                if(server.isEmpty())headers.put("bW90aGFmYWth","1");else{if(!StreamProtocol.validServer(server))throw new IOException("Invalid server");headers.put("X-Only-Sources","1");headers.put("X-Server",server);}
                String raw=text(StreamProtocol.BASE+path,headers,request,"Flixer authenticated request");request.check();
                String decoded;try{decoded=StreamDecoder.nativeDecode(raw,key);}catch(IOException failure){throw new IOException("Flixer response decode failed",failure);}
                request.check();try{return new JSONObject(decoded);}catch(org.json.JSONException failure){throw new IOException("Flixer decoded response was not valid JSON",failure);}
            }finally{StreamDecoder.nativeEnd();}
        }
    }
    static String markerFromScript(String script) throws IOException {
        Matcher match=Pattern.compile("[\\\"']x-fingerprint-lite[\\\"']\\s*,\\s*[\\\"']([A-Za-z0-9]{8,63})[\\\"']").matcher(script);
        if(!match.find())throw new IOException("Flixer client marker discovery failed");return match.group(1);
    }
    private static String flixerMarker(Request request) throws IOException {
        String page=text("https://flixer.gd/",Collections.emptyMap(),request,"Flixer client page request");
        Matcher asset=Pattern.compile("/assets/js/index-[A-Za-z0-9._-]+\\.js").matcher(page);
        if(!asset.find())throw new IOException("Flixer client asset discovery failed");
        Map<String,String> headers=Collections.singletonMap("Referer","https://flixer.gd/");
        return markerFromScript(text("https://flixer.gd"+asset.group(),headers,request,"Flixer client asset request"));
    }
    private static HttpsURLConnection connect(String url,Map<String,String> headers,Request request) throws IOException {
        request.check();if(!CatalogItem.validStream(url))throw new IOException("Invalid HTTPS media URL");
        HttpsURLConnection connection=(HttpsURLConnection)new URL(url).openConnection();request.connection=connection;
        connection.setConnectTimeout(7000);connection.setReadTimeout(12000);connection.setInstanceFollowRedirects(false);connection.setRequestProperty("User-Agent",StreamProtocol.UA);
        for(Map.Entry<String,String> header:headers.entrySet())connection.setRequestProperty(header.getKey(),header.getValue());
        request.check();return connection;
    }
    private static String text(String url,Map<String,String> headers,Request request,String stage) throws IOException {
        HttpsURLConnection connection=connect(url,headers,request);
        try{
            int code=connection.getResponseCode();if(code!=200)throw new IOException(stage+" failed (HTTP "+code+")");
            if(connection.getContentLengthLong()>2*1024*1024)throw new IOException("Provider response is too large");
            try(InputStream in=connection.getInputStream();ByteArrayOutputStream out=new ByteArrayOutputStream()){
                byte[] buffer=new byte[8192];int n;while((n=in.read(buffer))!=-1){request.check();if(out.size()+n>2*1024*1024)throw new IOException("Provider response is too large");out.write(buffer,0,n);}
                return new String(out.toByteArray(),StandardCharsets.UTF_8);
            }
        }finally{request.connection=null;connection.disconnect();}
    }
    private static boolean compatibleVariant(String header){
        String lower=header.toLowerCase(Locale.ROOT);
        if((lower.contains("hvc1")||lower.contains("hev1")||lower.contains("av01"))&&
           !lower.contains("avc1")&&!lower.contains("avc3")&&!lower.contains("h264"))return false;
        Matcher size=Pattern.compile("RESOLUTION=([0-9]+)x([0-9]+)",Pattern.CASE_INSENSITIVE).matcher(header);
        if(!size.find())return true;
        try{
            int width=Integer.parseInt(size.group(1)),height=Integer.parseInt(size.group(2));
            return width>0&&width<=1920&&height>0&&height<=1080;
        }catch(NumberFormatException invalid){return false;}
    }
    static List<String> hlsEntries(String playlist){
        boolean master=playlist.contains("#EXT-X-STREAM-INF:");
        ArrayList<String> entries=new ArrayList<>();
        String variant=null;
        for(String raw:playlist.split("\\r?\\n")){
            String line=raw.trim();
            if(line.startsWith("#EXT-X-STREAM-INF:")){variant=line;continue;}
            if(line.isEmpty()||line.startsWith("#"))continue;
            if(!master||variant!=null&&compatibleVariant(variant)){
                entries.add(line);
                if(!master||entries.size()==3)break;
            }
            variant=null;
        }
        return entries;
    }
    static boolean compatibleHls(String playlist){return !hlsEntries(playlist).isEmpty();}
    static String firstHlsEntry(String playlist){
        List<String> entries=hlsEntries(playlist);
        return entries.isEmpty()?null:entries.get(0);
    }
    static boolean mediaPrefix(byte[] data,int length,String type){
        String mime=type==null?"":type.toLowerCase(Locale.ROOT);
        if(length==0||mime.startsWith("image/")||mime.startsWith("text/html"))return false;
        if(length>=4&&(data[0]&255)==0x89&&data[1]=='P'&&data[2]=='N'&&data[3]=='G')return false;
        if(length>=3&&(data[0]&255)==0xff&&(data[1]&255)==0xd8&&(data[2]&255)==0xff)return false;
        String head=new String(data,0,Math.min(length,32),StandardCharsets.UTF_8).trim().toLowerCase(Locale.ROOT);
        return !head.startsWith("gif87a")&&!head.startsWith("gif89a")&&!head.startsWith("<html")&&!head.startsWith("<!doc");
    }
    static void probe(StreamProtocol.Stream stream,Request request) throws IOException {probe(stream,stream.url,new HashMap<>(stream.headers),request,0);}
    private static void probe(StreamProtocol.Stream stream,String initialUrl,Map<String,String> headers,Request request,int depth) throws IOException {
        if(depth>3)throw new IOException("HLS playlist nesting exceeded");
        String url=initialUrl;headers.put("Range","bytes=0-65535");
        for(int redirect=0;redirect<=3;redirect++){
            HttpsURLConnection connection=connect(url,headers,request);
            try{
                int code=connection.getResponseCode();
                if(code>=300&&code<400){String location=connection.getHeaderField("Location");if(location==null)throw new IOException("Missing stream redirect");url=new URL(new URL(url),location).toString();continue;}
                if(code!=200&&code!=206)throw new IOException("Stream is unavailable");
                String type=connection.getContentType();
                try(InputStream in=connection.getInputStream()){
                    byte[] prefix=new byte[32768];int used=0,n;while(used<prefix.length&&(n=in.read(prefix,used,prefix.length-used))>0){request.check();used+=n;}
                    String head=new String(prefix,0,used,StandardCharsets.UTF_8).trim();
                    if(head.startsWith("#EXTM3U")||(type!=null&&type.toLowerCase(Locale.ROOT).contains("mpegurl"))){
                        List<String> entries=hlsEntries(head);
                        if(entries.isEmpty())throw new IOException("Server has no compatible H.264 rendition");
                        stream.mime="application/x-mpegURL";
                        IOException last=null;
                        for(String entry:entries){
                            try{probe(stream,new URL(new URL(url),entry).toString(),headers,request,depth+1);return;}
                            catch(IOException failure){request.check();last=failure;}
                        }
                        throw new IOException("No playable HLS media entry",last);
                    }
                    if(!mediaPrefix(prefix,used,type))throw new IOException("Server returned a non-video response");
                    return;
                }
            }finally{request.connection=null;connection.disconnect();}
        }
        throw new IOException("Too many media redirects");
    }
}
