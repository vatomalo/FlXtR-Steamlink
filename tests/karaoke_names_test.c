#define main shell_main
#include "../src/shell.c"
#undef main
#include <assert.h>
int main(void){
    char directory[]="/tmp/flxtr-names-XXXXXX",name[80];
    assert(mkdtemp(directory)&&!chdir(directory));
    FILE *f=fopen("karaoke-setlist.tsv","w");fputs("68BQzFm8mkQ\t林志炫 - 單身情歌\tzh\n",f);fclose(f);
    f=fopen("karaoke-names.tsv","w");fputs("zh-mo-li-hua\t茉莉花 (Jasmine Flower)\n",f);fclose(f);
    karaoke_name("karaoke-yt-68BQzFm8mkQ.mp4",name,sizeof(name));assert(!strcmp(name,"林志炫 - 單身情歌"));
    karaoke_name("zh-mo-li-hua.mp4",name,sizeof(name));assert(!strcmp(name,"茉莉花 (Jasmine Flower)"));
    karaoke_name("karaoke-my_song.mp4",name,sizeof(name));assert(!strcmp(name,"my song"));
    karaoke_name("karaoke-yt-68BQzFm8mkQ.mp4",name,9);assert(!strcmp(name,"林志"));
    assert(menu_cjk("單身")&&!menu_cjk("Beyonc\xc3\xa9")&&!menu_cjk("Don\xe2\x80\x99t"));
    assert(menu_cjk_prefix("單身情歌",5)==6);
    /* Draw both kinds of title for a look at the result. */
    const char *font=getenv("TEST_FONT"),*shot=getenv("TEST_SHOT");
    if(font&&shot){
        mkdir("assets",0700);assert(!symlink(font,"assets/karaoke-cjk.ttf"));
        SDL_Surface *page=SDL_CreateRGBSurfaceWithFormat(0,960,200,32,SDL_PIXELFORMAT_ARGB8888);
        renderer=SDL_CreateSoftwareRenderer(page);assert(renderer);
        SDL_FillRect(page,NULL,0xff101820);
        SDL_Color ink={120,255,170,255},white={255,255,255,255};
        text(20,15,"林志炫 - 單身情歌",2,ink,35);text(20,47,"劉德華 - 男人哭吧不是罪",2,white,35);
        text(20,79,"LIONEL RICHIE - STUCK ON YOU",2,white,35);text(500,15,"劉德華 - 男人哭吧不是罪",1,ink,22);
        text(500,47,"茉莉花 (Jasmine Flower)",2,white,35);wrap(20,120,"劉德華 - 男人哭吧不是罪",32,2,white);
        wrap_detail(500,120,"張信哲 - 別怕我傷心",2,ink);
        SDL_RenderPresent(renderer);assert(!SDL_SaveBMP(page,shot));
    }
    puts("PASS: karaoke names");return 0;
}
