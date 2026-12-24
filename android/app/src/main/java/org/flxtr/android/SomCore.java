package org.flxtr.android;

import android.content.Context;
import org.json.JSONArray;
import org.json.JSONObject;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.*;
import java.util.zip.GZIPInputStream;

/**
 * The Secret of Mana AI core, updated without a new APK.
 *
 * Reads the channel scripts/publish-som-core.py moves, checks the package and
 * keeps the core in the app's own files. The core in the APK is never touched:
 * removing the downloaded one brings it back. An app update also goes back to
 * the APK's core, which is then the newer of the two.
 */
final class SomCore {
    static final String CHANNEL=AndroidRelease.ROOT+"som-core-channel-testing/som-core-channel.json";
    private static final int MAX_PACKAGE=32*1024*1024,MAX_CORE=64*1024*1024;
    /* retro_jni.cpp gives the SOM core its data folder by this file name. */
    private static final String FILE="libflxtr_som_ai.so";
    private static final String CORE="som_ultimate_libretro.so";

    static final class Release {
        final String version,date,url,sha256,target;
        Release(JSONObject json,String target)throws Exception{
            String number=json.getString("version"),commit=json.getString("commit"),tag=json.getString("release");
            JSONObject found=null;JSONArray packages=json.getJSONArray("packages");
            for(int i=0;i<packages.length();i++)if(packages.getJSONObject(i).getString("target").equals(target))found=packages.getJSONObject(i);
            if(found==null)throw new IOException("The SOM core channel has no "+target+" package.");
            String file=found.getString("file");sha256=found.getString("sha256");
            if(!number.matches("[0-9A-Za-z.-]{1,40}")||!commit.matches("[0-9a-f]{40}")||!tag.matches("som-core-[0-9A-Za-z.-]{1,80}")||!file.matches("som-ultimate-[0-9A-Za-z._-]{1,100}\\.tar\\.gz")||!sha256.matches("[0-9a-f]{64}"))throw new IOException("The SOM core channel file is not valid.");
            this.target=target;version=number+"+"+commit.substring(0,12);
            String published=json.optString("published_utc");date=published.length()>=10?published.substring(0,10):"";
            url=AndroidRelease.ROOT+tag+"/"+file;
        }
    }

    private SomCore(){}
    static String target(){return android.os.Process.is64Bit()?"android-arm64":"android-armv7";}
    private static File folder(Context context){return new File(context.getFilesDir(),"som-core");}
    private static int appVersion(Context context)throws Exception{return context.getPackageManager().getPackageInfo(context.getPackageName(),0).versionCode;}

    /** Version of the downloaded core in use, or null when the APK's core is used. */
    static String installed(Context context){
        try{
            File folder=folder(context);if(!new File(folder,FILE).isFile())return null;
            JSONObject info=new JSONObject(new String(java.nio.file.Files.readAllBytes(new File(folder,"core.json").toPath()),StandardCharsets.UTF_8));
            return info.getInt("app")==appVersion(context)&&info.getString("target").equals(target())?info.getString("version"):null;
        }catch(Exception missing){return null;}
    }
    /** Version of the core built into the app. */
    static String builtIn(Context context){
        String name=RetroActivity.coreInfo(new File(context.getApplicationInfo().nativeLibraryDir,FILE).getAbsolutePath());
        return name!=null&&name.startsWith("SOM Ultimate ")?name.substring(13):"built into the app";
    }
    /** The downloaded core's file, or null for the APK's core. */
    static File library(Context context){return installed(context)==null?null:new File(folder(context),FILE);}
    static void useBuiltIn(Context context){File folder=folder(context);new File(folder,"core.json").delete();new File(folder,FILE).delete();}

    static Release check(StreamResolver.Request request)throws Exception{
        String text;
        try{text=MediaHttp.text(CHANNEL+"?check="+System.currentTimeMillis(),Collections.singletonMap("Cache-Control","no-cache"),65536,request);}
        catch(IOException unavailable){request.check();throw new IOException("No published SOM core could be reached. The installed core is kept.",unavailable);}
        return new Release(new JSONObject(text),target());
    }
    static void install(Context context,Release release,StreamResolver.Request request)throws Exception{
        byte[] data=MediaHttp.bytes(release.url,Collections.emptyMap(),MAX_PACKAGE,request);
        if(!sha256(data).equals(release.sha256))throw new IOException("The downloaded SOM core has the wrong checksum. The installed core is kept.");
        byte[] core=unpack(data,release.target);
        File folder=folder(context),part=new File(folder,"next.so"),file=new File(folder,FILE),info=new File(folder,"core.json"),nextInfo=new File(folder,"core.json.next");
        if(!folder.isDirectory()&&!folder.mkdirs())throw new IOException("Cannot create the SOM core folder.");
        try{
            part.delete();
            try(FileOutputStream out=new FileOutputStream(part)){out.write(core);out.getFD().sync();}
            // Newer Android versions only load downloaded code that is read-only.
            if(!part.setReadOnly())throw new IOException("Cannot protect the SOM core file.");
            String name=RetroActivity.coreInfo(part.getAbsolutePath());
            if(name==null||!name.equals("SOM Ultimate "+release.version))throw new IOException("The new SOM core does not start on this device. The installed core is kept.");
            try(FileOutputStream out=new FileOutputStream(nextInfo)){out.write(new JSONObject().put("version",release.version).put("target",release.target).put("app",appVersion(context)).toString().getBytes(StandardCharsets.UTF_8));out.getFD().sync();}
            request.check();
            // Without core.json the APK's core is used, so a stop in between is safe.
            info.delete();
            if(!part.renameTo(file)||!nextInfo.renameTo(info))throw new IOException("Cannot save the SOM core.");
        }finally{part.delete();nextInfo.delete();}
    }

    static String sha256(byte[] data)throws Exception{StringBuilder hash=new StringBuilder();for(byte b:MessageDigest.getInstance("SHA-256").digest(data))hash.append(String.format(Locale.US,"%02x",b&255));return hash.toString();}

    /** The core out of a package, checked against the package's own lists. */
    static byte[] unpack(byte[] archive,String target)throws Exception{
        Map<String,byte[]> files=new HashMap<>();
        Set<String> wanted=new HashSet<>(Arrays.asList(target+"/"+CORE,target+"/BUILD.txt",target+"/SHA256SUMS"));
        try(DataInputStream in=new DataInputStream(new BufferedInputStream(new GZIPInputStream(new ByteArrayInputStream(archive))))){
            byte[] header=new byte[512];long total=0;
            while(true){
                in.readFully(header);if(header[0]==0)break;
                String name=field(header,0,100),octal=field(header,124,12).trim();
                if(!octal.matches("[0-7]{1,11}"))throw new IOException("Unsafe SOM core package.");
                long size=Long.parseLong(octal,8),padded=(size+511)/512*512;
                total+=padded;if(total>MAX_CORE)throw new IOException("The SOM core package is too large.");
                byte[] body=new byte[(int)padded];in.readFully(body);
                if(!wanted.contains(name))continue;
                if(header[156]!='0'&&header[156]!=0||files.put(name,Arrays.copyOf(body,(int)size))!=null)throw new IOException("Unsafe SOM core package.");
            }
        }catch(EOFException cut){throw new IOException("The SOM core package is incomplete.",cut);}
        if(!files.keySet().equals(wanted))throw new IOException("The SOM core package is incomplete.");
        byte[] core=files.get(target+"/"+CORE);
        if(!lines(files.get(target+"/BUILD.txt")).contains("target="+target))throw new IOException("The SOM core package is for another device.");
        if(!lines(files.get(target+"/SHA256SUMS")).contains(sha256(core)+"  "+CORE))throw new IOException("The SOM core does not match its checksum list.");
        int machine=target.equals("android-arm64")?183:40;
        if(core.length<64||core[0]!=0x7f||core[1]!='E'||core[2]!='L'||core[3]!='F'||(core[18]&255)!=machine||core[19]!=0)throw new IOException("The SOM core is not built for this device.");
        return core;
    }
    private static List<String> lines(byte[] text){return Arrays.asList(new String(text,StandardCharsets.UTF_8).split("\r?\n"));}
    private static String field(byte[] header,int from,int length){int end=from;while(end<from+length&&header[end]!=0)end++;return new String(header,from,end-from,StandardCharsets.UTF_8);}
}
