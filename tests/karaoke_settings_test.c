#define main shell_main
#include "../src/shell.c"
#undef main
#include <assert.h>

int main(void){
    char directory[]="/tmp/flxtr-ultrastar-XXXXXX";
    assert(mkdtemp(directory)&&chdir(directory)==0);
    settings_on=1;
    assert(unsetenv("FLXTR_ULTRASTAR_HANDOFF")==0);
    settings_tab=SETTINGS_STREAMING;
    settings_row=-1;
    action(SDLK_TAB);
    assert(settings_tab==SETTINGS_KARAOKE);
    action(SDLK_DOWN);
    assert(settings_id()==47);
    action(SDLK_RETURN);
    assert(running&&!karaoke_exit&&strstr(status,"INSTALL ULTRASTARDX"));

    assert(mkdir("ultrastardx",0700)==0);
    FILE *script=fopen("ultrastardx/run.sh","w");
    assert(script);
    fclose(script);
    assert(chmod("ultrastardx/run.sh",0700)==0);
    script=fopen("karaoke-run.sh","w");
    assert(script);
    fclose(script);
    action(SDLK_RIGHT);
    assert(running&&!karaoke_exit);
    action(SDLK_RETURN);
    assert(running&&!karaoke_exit&&strstr(status,"RELAUNCH FLXTR"));
    assert(setenv("FLXTR_ULTRASTAR_HANDOFF","1",1)==0);
    action(SDLK_RETURN);
    assert(!running&&karaoke_exit);

    unlink("settings.cfg");
    unlink("streaming.cfg");
    unlink("streaming-audio.txt");
    unlink("tv-gambits.cfg");
    unlink("ultrastardx/run.sh");
    unlink("karaoke-run.sh");
    assert(rmdir("ultrastardx")==0);
    assert(chdir("/tmp")==0&&rmdir(directory)==0);
    puts("PASS: Karaoke settings exposes UltraStar and enters the display handoff");
    return 0;
}
