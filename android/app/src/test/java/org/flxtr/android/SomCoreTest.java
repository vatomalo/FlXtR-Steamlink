package org.flxtr.android;
import org.json.*;
import org.junit.Test;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.zip.GZIPOutputStream;
import static org.junit.Assert.*;

public class SomCoreTest {
    private static final String TARGET="android-arm64",COMMIT="98ac0baa9a8421f148c89d03b9cfd62a89ae3083";
    private JSONObject channel()throws Exception{return new JSONObject().put("version","0.9.0-alpha.1").put("commit",COMMIT).put("release","som-core-0.9.0-alpha.1-98ac0baa9a84").put("published_utc","2026-12-25T10:00:00Z")
        .put("packages",new JSONArray().put(new JSONObject().put("target",TARGET).put("file","som-ultimate-0.9.0-alpha.1-98ac0baa9a84-android-arm64.tar.gz").put("sha256",new String(new char[64]).replace('\0','a'))));}
    private void refused(JSONObject json,String target){try{new SomCore.Release(json,target);fail(json.toString());}catch(Exception expected){}}
    @Test public void readsThePackageForThisDevice()throws Exception{
        SomCore.Release r=new SomCore.Release(channel(),TARGET);
        assertEquals("0.9.0-alpha.1+98ac0baa9a84",r.version);assertEquals("2026-12-25",r.date);
        assertEquals(AndroidRelease.ROOT+"som-core-0.9.0-alpha.1-98ac0baa9a84/som-ultimate-0.9.0-alpha.1-98ac0baa9a84-android-arm64.tar.gz",r.url);
        refused(channel(),"android-armv7");
    }
    @Test public void refusesNamesThatLeaveTheRelease()throws Exception{
        refused(channel().put("release","../../other/releases/download/x"),TARGET);refused(channel().put("commit","main"),TARGET);
        for(String file:new String[]{"../som-ultimate-1.tar.gz","som-ultimate-1.apk","som-ultimate-a/b.tar.gz"}){JSONObject j=channel();j.getJSONArray("packages").getJSONObject(0).put("file",file);refused(j,TARGET);}
    }
    private static byte[] elf(int machine){byte[] b=new byte[2000];b[0]=0x7f;b[1]='E';b[2]='L';b[3]='F';b[18]=(byte)machine;return b;}
    private static void entry(OutputStream out,String name,byte[] body,char type)throws Exception{
        byte[] h=new byte[512],n=name.getBytes(StandardCharsets.UTF_8),s=String.format("%011o",body.length).getBytes(StandardCharsets.US_ASCII);
        System.arraycopy(n,0,h,0,n.length);System.arraycopy(s,0,h,124,s.length);h[156]=(byte)type;out.write(h);out.write(body);out.write(new byte[(512-body.length%512)%512]);
    }
    private static byte[] tar(byte[] core,String target,String sum,char type)throws Exception{
        ByteArrayOutputStream bytes=new ByteArrayOutputStream();
        try(OutputStream out=new GZIPOutputStream(bytes)){
            entry(out,TARGET+"/",new byte[0],'5');entry(out,TARGET+"/SHA256SUMS",(sum+"  som_ultimate_libretro.so\n").getBytes(StandardCharsets.UTF_8),'0');
            entry(out,TARGET+"/README.md","text".getBytes(StandardCharsets.UTF_8),'0');entry(out,TARGET+"/som_ultimate_libretro.so",core,type);
            entry(out,TARGET+"/BUILD.txt",("name=SOM Ultimate\ntarget="+target+"\n").getBytes(StandardCharsets.UTF_8),'0');out.write(new byte[1024]);
        }
        return bytes.toByteArray();
    }
    private void rejected(byte[] archive){try{SomCore.unpack(archive,TARGET);fail("accepted");}catch(Exception expected){}}
    @Test public void unpacksOnlyAMatchingCore()throws Exception{
        byte[] core=elf(183);String sum=SomCore.sha256(core);
        assertArrayEquals(core,SomCore.unpack(tar(core,TARGET,sum,'0'),TARGET));
        rejected(tar(core,"android-armv7",sum,'0'));rejected(tar(core,TARGET,SomCore.sha256(new byte[1]),'0'));rejected(tar(core,TARGET,sum,'2'));
        byte[] arm=elf(40);rejected(tar(arm,TARGET,SomCore.sha256(arm),'0'));
        byte[] whole=tar(core,TARGET,sum,'0');rejected(java.util.Arrays.copyOf(whole,whole.length/2));
    }
    /** The real package from scripts/build-som-core.sh, when a build is at hand. */
    @Test public void unpacksARealPackage()throws Exception{
        String path=System.getenv("FLXTR_SOM_CORE_PACKAGE");org.junit.Assume.assumeTrue(path!=null);
        assertTrue(SomCore.unpack(java.nio.file.Files.readAllBytes(new File(path).toPath()),TARGET).length>500000);
    }
}
