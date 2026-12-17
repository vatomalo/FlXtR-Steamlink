#define main shell_main
#include "../src/shell.c"
#undef main
#include <assert.h>
static void script(const char *name,const char *body){FILE *f=fopen(name,"w");assert(f);fputs(body,f);fclose(f);assert(!chmod(name,0700));}
int main(void){
    char temp[]="/tmp/flxtr-tv-XXXXXX";assert(mkdtemp(temp));assert(!chdir(temp));load_settings();
    assert(tv_valid(tv_blocks));assert(tv_block_at(tv_blocks,14)==4);assert(tv_block_at(tv_blocks,15)==5);assert(tv_block_at(tv_blocks,17)==6);assert(tv_block_at(tv_blocks,19)==7);assert(tv_block_at(tv_blocks,22)==8);
    tv_blocks[3].hour=12;tv_blocks[3].genre=6;tv_blocks[3].marathon=1;save_settings();memset(tv_blocks,0,sizeof(tv_blocks));load_settings();assert(tv_blocks[3].hour==12&&tv_blocks[3].genre==6&&tv_blocks[3].marathon==1);
    tv_blocks[0].hour=3;save_settings();load_settings();assert(tv_valid(tv_blocks)&&tv_blocks[0].hour==0);
    tv_progress_save(1396,1,1);tv_progress_save(1396,1,2);TvProgress rows[256];assert(tv_progress_read(rows)==1&&rows[0].episode==2);
    unlink("tv-progress.tsv");
    SDL_setenv("SDL_VIDEODRIVER","dummy",1);assert(!SDL_Init(SDL_INIT_TIMER));assert(!open_ui());browse.mode=11;
    settings_on=1;settings_tab=SETTINGS_TV;settings_row=0;action(SDLK_RETURN);assert(tv_schedule_on);tv_column=0;tv_row=0;action(SDLK_RIGHT);assert(!tv_blocks[0].hour);action(SDLK_ESCAPE);settings_on=0;
    script("greenlink-catalog","#!/bin/sh\ncase \"$1\" in\ntv-pick) printf 'TEST SHOW\\tTV\\t\\t\\tepisode\\t1396\\t1\\t2\\n';;\nsource) printf 'alpha\\tSERVER\\t\\t\\tserver\\t1396\\t1\\t2\\n';;\nquality) printf 'AUTO\\tBEST\\t\\thttps://example.org/video.mp4\\tsource\\t1396\\t1\\t2\\n';;\nesac\n");
    script("greenlink-player","#!/bin/sh\nexit 0\n");
    tv_active=1;player_pid=123;tv_tick();assert(!catalog_pid);player_pid=0;
    tv_next_at=0;tv_tick();assert(catalog_pid);Uint32 start=SDL_GetTicks();
    while(catalog_pid||player_pid){assert(SDL_GetTicks()-start<5000);if(catalog_pid)finish_catalog();if(player_pid){int code;if(waitpid(player_pid,&code,WNOHANG)==player_pid)finish_player(code);}SDL_Delay(1);}
    assert(tv_active&&!tv_attempts&&tv_progress_read(rows)==1&&rows[0].id==1396&&rows[0].episode==2);
    FILE *f=fopen("playback-request","w");assert(f);fputs("7 10 0 0 2 0\n",f);fclose(f);close_ui();finish_player(40<<8);assert(!tv_active);
    tv_break_due=0;tv_active=1;tv_attempts=12;tv_next_at=0;tv_tick();assert(!tv_active&&!catalog_pid);
    assert(tv_sequence("sequence")==0&&tv_sequence("sequence")==1&&tv_sequence("sequence")==2);
    unlink("tv-recent.tsv");for(int i=1;i<=40;i++)tv_recent_add(i,1,1);
    TvRecent recent[32];assert(tv_recent_read(recent)==32&&recent[0].id==9&&recent[31].id==40);
    assert(!tv_recent_has(8,1,1,0)&&tv_recent_has(9,1,1,0));
    assert(!tv_recent_has(34,1,2,1)&&tv_recent_has(35,1,2,1)&&!tv_recent_has(35,1,2,0));
    /* The episode process starts buffering before an ad, and waits for it. */
    script("greenlink-player","#!/usr/bin/python3\nimport os,sys\na=sys.argv\nif '--preload-fd' in a:\n f=int(a[a.index('--preload-fd')+1]);open('events','a').write('preload\\n');assert os.read(f,1)==b'G';open('events','a').write('episode\\n')\nelse:\n open('events','a').write('ad\\n')\n");
    script("greenlink-catalog","#!/bin/sh\ncase \"$1\" in\ntv-pick) printf 'TEST SHOW\\tTV\\t\\t\\tepisode\\t1396\\t1\\t3\\n';;\nsource) printf 'echo\\tSERVER\\t\\t\\tserver\\t1396\\t1\\t3\\n';;\nquality) printf 'AUTO\\tBEST\\t\\thttps://example.org/video.mp4\\tsource\\t1396\\t1\\t3\\n';;\ntv-break) sleep 0.1; printf 'AD\\tAD\\t\\thttps://example.org/ad.mp4\\ttv-break\\t0\\t0\\t0\\n';;\nesac\n");
    tv_active=1;tv_attempts=0;tv_break_due=1;tv_tick();assert(catalog_pid&&pending.mode==12);
    start=SDL_GetTicks();
    while(catalog_pid||player_pid||tv_buffer_pid){assert(SDL_GetTicks()-start<5000);if(catalog_pid)finish_catalog();if(player_pid){int code;if(waitpid(player_pid,&code,WNOHANG)==player_pid)finish_player(code);}SDL_Delay(1);}
    f=fopen("events","r");assert(f);char events[128]={0};fread(events,1,sizeof(events)-1,f);fclose(f);assert(!strcmp(events,"preload\nad\nepisode\n"));
    assert(tv_active&&!tv_prepared&&!tv_in_break&&tv_progress_read(rows)==1&&rows[0].episode==3);
    /* Cancelling during ad lookup also reaps the waiting episode. */
    tv_active=auto_active=1;tv_break_due=1;tv_next_at=0;
    Title prepared={.url="https://example.org/video.mp4",.kind="episode",.id=1396,.season=1,.episode=4};
    tv_stage_source(&prepared);assert(tv_buffer_pid&&catalog_pid&&tv_prepared);
    action(SDLK_ESCAPE);assert(!tv_buffer_pid&&!catalog_pid&&!tv_prepared&&!tv_active);
    /* An oversized stream falls through to the queued title without another pick. */
    script("greenlink-catalog","#!/bin/sh\ncase \"$1\" in\ntv-pick) printf 'FIRST\\tTV MODE / 10 MIN\\t\\t\\tepisode\\t1111\\t1\\t1\\nBACKUP\\tTV MODE / 10 MIN\\t\\t\\tepisode\\t2222\\t1\\t1\\n'; echo pick >> picks;;\nsource) printf 'alpha\\tSERVER\\t\\t\\tserver\\t%s\\t1\\t1\\n' \"$4\";;\nquality) printf 'AUTO\\tBEST\\t\\thttps://example.org/%s.mp4\\tsource\\t%s\\t1\\t1\\n' \"$4\" \"$4\";;\nesac\n");
    script("greenlink-player","#!/bin/sh\ncase \"$1\" in */1111.mp4) exit 49;; esac\nexit 0\n");
    tv_active=1;tv_attempts=0;tv_next_at=0;tv_break_due=0;tv_tick();
    start=SDL_GetTicks();
    int backup_finished=0;
    while(!backup_finished){
        assert(SDL_GetTicks()-start<5000);
        if(catalog_pid)finish_catalog();
        if(player_pid){int code;if(waitpid(player_pid,&code,WNOHANG)==player_pid)finish_player(code);}
        for(int i=0,n=tv_progress_read(rows);i<n;i++)if(rows[i].id==2222)backup_finished=1;
        if(!backup_finished)tv_tick();
        SDL_Delay(1);
    }
    assert(tv_play_closed(1111,1,1));
    f=fopen("picks","r");assert(f&&fgets(events,sizeof(events),f)&&!strcmp(events,"pick\n")&&fgetc(f)==EOF);fclose(f);
    tv_active=0;browse=(Browse){7,3,0,0,0,0,"",""};
    action(SDLK_y);assert(filters_on);action(SDLK_RIGHT);assert(browse.id==1&&browse.season==0);
    action(SDLK_DOWN);action(SDLK_RIGHT);assert(browse.id==1&&browse.season==1);
    action(SDLK_ESCAPE);assert(!filters_on&&!browse.id&&!browse.season);
    action(SDLK_y);action(SDLK_RIGHT);action(SDLK_RETURN);assert(pending.mode==7&&pending.id==1&&pending.season==0&&pending.page==1);
    while(catalog_pid){finish_catalog();SDL_Delay(1);}
    close_ui();SDL_Quit();
    puts("PASS: schedule boundaries, editable settings, validation, completion progress, no mid-episode switch, TV stop and bounded retries");return 0;
}
