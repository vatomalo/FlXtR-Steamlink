#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../src/karaoke_guide.h"

int main(void){
    char temp[]="/tmp/flxtr-native-karaoke-XXXXXX";assert(mkdtemp(temp));assert(!chdir(temp));
    assert(!mkdir("phone-files",0700));
    const char *video="phone-files/karaoke-example.mp4",*guide="phone-files/karaoke-example.flxguide";
    FILE *file=fopen(video,"w");assert(file);fclose(file);
    file=fopen(guide,"w");assert(file);
    fputs("FLXTR-KARAOKE-1\nL\t0\t4000\tSing with me\n"
          "N\t500\t2500\t0\nC\t3100\t4400\tC\n"
          "N\t1000\t3000\t7\nN\t4100\t5000\t700\n",file);
    char prefix[80];memset(prefix,'A',sizeof(prefix)-1);prefix[sizeof(prefix)-1]=0;
    fprintf(file,"L\t4500\t6000\t%s你好\n",prefix);
    fclose(file);

    static KaraokeGuide chart;
    char path[256];
    assert(karaoke_guide_path(video,path,sizeof(path))&&!strcmp(path,guide));
    assert(!karaoke_guide_path(guide,path,sizeof(path)));
    assert(!karaoke_guide_path("https://example.org/karaoke-example.mp4",path,sizeof(path)));
    assert(karaoke_guide_load(&chart,guide,KARAOKE_ALL)==4);
    assert(chart.cues[0].kind=='L'&&!strcmp(chart.cues[0].text,"Sing with me"));
    assert(chart.cues[1].kind=='N'&&chart.cues[1].pitch==0);
    assert(chart.cues[2].kind=='C'&&!strcmp(chart.cues[2].text,"C"));
    assert(chart.cues[3].kind=='L'&&strlen(chart.cues[3].text)==79);
    assert(karaoke_guide_load(&chart,guide,KARAOKE_CHORDS)==4&&chart.features==KARAOKE_CHORDS);
    assert(karaoke_guide_has(&chart,KARAOKE_CHORDS));
    assert(!karaoke_guide_has(&chart,KARAOKE_LYRICS|KARAOKE_PITCH));
    assert(!karaoke_guide_load(&chart,guide,0));
    assert(karaoke_video_title("Bonnie Tyler - Total Eclipse of the Heart (Karaoke With Lyrics)"));
    assert(karaoke_video_title("Persona 5 - Life Will Change - KARAOKE Instrumental"));
    assert(karaoke_video_title("Song (Off Vocal)"));
    assert(karaoke_video_title("月亮代表我的心 伴奏"));
    assert(karaoke_video_title("月亮代表我的心（卡拉ＯＫ）"));
    assert(karaoke_video_title("月亮代表我的心 KTV"));
    assert(!karaoke_video_title("月亮代表我的心 官方MV"));
    assert(!karaoke_video_title("Bonnie Tyler - Total Eclipse of the Heart (Official Video)"));
    unlink(video);unlink(guide);rmdir("phone-files");assert(!chdir("/tmp"));assert(!rmdir(temp));
    puts("PASS: native karaoke matching, lyric/pitch/chord input, malformed timing and independent guide settings, karaoke video titles");
    return 0;
}
