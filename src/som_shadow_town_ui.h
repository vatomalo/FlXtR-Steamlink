#ifndef FLXTR_SOM_SHADOW_TOWN_UI_H
#define FLXTR_SOM_SHADOW_TOWN_UI_H
/* Isolated original venue art. This is deliberately a light software renderer
 * for the alpha, not an assertion that a native generated map is installed. */
#include "som_shadow_town.h"

static void swt_wrap(uint8_t *pixels,size_t pitch,int format,const char *message,unsigned y,unsigned rows,uint32_t ink){
    for(unsigned row=0;row<rows&&*message;row++){
        char line[40];size_t len=strlen(message),cut=len>38u?38u:len;
        if(len>cut){while(cut&&message[cut]!=' ')cut--;if(!cut)cut=38u;}
        snprintf(line,sizeof(line),"%.*s",(int)cut,message);
        som_overlay_label(pixels,256,224,pitch,format,line,128,(int)y+10*(int)row,1,ink);
        message+=cut;while(*message==' ')message++;
    }
}
static void swt_draw(SwTown *v,int format,retro_video_refresh_t video){
    if(!video)return;
    static uint32_t buffer[256*224];uint8_t *pixels=(uint8_t*)buffer;
    const size_t pitch=256u*(format==1?4u:2u);
    const MpWorld *w=&v->game;const MpShSession *s=&w->s;
    const uint32_t ink=som_overlay_color(format,239,234,205);
    char line[96];
#define SWT_RECT(x,y,a,b,r,g,c) som_overlay_fill(pixels,pitch,format,x,y,a,b,som_overlay_color(format,r,g,c))
#define SWT_LABEL(t,y) som_overlay_label(pixels,256,224,pitch,format,t,128,y,1,ink)
    SWT_RECT(0,0,256,224,19,22,35);
    if(v->panel==SWT_JOURNAL){
        char rows[MP_UI_LINES][MP_UI_COLS+1u];uint8_t colors[MP_UI_LINES];
        unsigned n=mp_journal_lines(&v->journal,w,rows,colors);
        for(unsigned i=0;i<n;i++){
            uint32_t color=colors[i]==MP_INK_BAD?som_overlay_color(format,255,140,135):colors[i]==MP_INK_GOOD?som_overlay_color(format,154,226,165):ink;
            som_overlay_label(pixels,256,224,pitch,format,rows[i],8,5+11*(int)i,0,color);
        }
        SWT_LABEL("A/B: BACK   Y: TRUTH AFTER GAME",211);
        video(pixels,256,224,pitch);return;
    }
    SWT_LABEL("TOWN OF SHADOWS",3);
    mpw_status(w,line,sizeof(line));SWT_LABEL(line,13);
    for(unsigned y=0;y<SA_H;y++)for(unsigned x=0;x<SA_W;x++){
        unsigned t=v->city.city_tiles[y][x],px=8+12*x,py=24+11*y;
        if(t==SA_CITY_BUILDING){
            SWT_RECT(px,py,12,11,w->night?49:96,w->night?41:58,w->night?57:62);
            SWT_RECT(px+1,py+1,10,4,w->night?72:145,w->night?51:83,w->night?68:83);
            SWT_RECT(px+4,py+6,4,5,42,35,43);
            SWT_RECT(px+1,py+6,2,2,205,172,87);
        }else if(t==SA_CITY_PARK){
            SWT_RECT(px,py,12,11,w->night?29:60,w->night?55:112,w->night?50:73);
            if((x+y)%3u==0){SWT_RECT(px+5,py+5,2,4,109,78,58);SWT_RECT(px+3,py+2,6,5,w->night?40:88,w->night?79:145,82);}
        }else if(t==SA_CITY_PLAZA){
            SWT_RECT(px,py,12,11,w->night?62:134,w->night?59:123,w->night?67:105);
            SWT_RECT(px,py,11,1,w->night?50:105,w->night?51:103,w->night?58:91);
        }else{
            SWT_RECT(px,py,12,11,w->night?43:91,w->night?44:89,w->night?59:91);
        }
    }
    const unsigned near=swt_near(v);
    for(unsigned order=0;order<s->n;order++){
        const unsigned i=(order+1u)%s->n; /* draw the human above overlapping markers */
        if(i&&w->gone[i])continue;
        const unsigned x=10+12*v->pos[i].x,y=24+11*v->pos[i].y;
        if(i==near)SWT_RECT(x-1,y,10,11,237,206,112);
        SWT_RECT(x,y+3,8,6,19,20,32);
        const unsigned r=i==0?85:105+(i*37u)%120u,g=i==0?218:104+(i*59u)%100u,b=i==0?235:98+(i*29u)%115u;
        SWT_RECT(x+1,y+3,6,5,r,g,b);
        SWT_RECT(x+2,y+1,4,3,244,210,167);
        SWT_RECT(x+1,y+9,2,1,29,26,35);SWT_RECT(x+5,y+9,2,1,29,26,35);
        if(w->say_seat==i&&w->say_until>w->now)SWT_RECT(x+2,y,4,1,255,242,175);
    }
    SWT_RECT(0,169,256,55,25,30,47);
    if(v->panel==SWT_PAUSE){
        SWT_LABEL("PAUSED",181);SWT_LABEL("START: RESUME   B: RETURN TO RPG",202);
    }else if(v->panel==SWT_CLAIM){
        SWT_LABEL("Choose what you claim to be",176);SWT_LABEL(mp_sh_roles[v->claim_role].name,190);
        SWT_LABEL("D-PAD: ROLE   A: CLAIM   B: BACK",209);
    }else if(v->panel==SWT_TALK){
        SWT_RECT(5,143,246,79,25,30,47);
        swt_wrap(pixels,pitch,format,v->prompt,146,2,ink);
        for(unsigned i=0;i<v->options;i++){
            unsigned y=168+11*i;
            if(i==v->selected)SWT_RECT(8,y-1,240,10,70,75,108);
            snprintf(line,sizeof(line),"%s %s",i==v->selected?">":" ",v->labels[i]);SWT_LABEL(line,y);
        }
    }else if(w->nnote){
        swt_wrap(pixels,pitch,format,w->note[0],173,4,ink);SWT_LABEL("A: CONTINUE",213);
    }else if(w->over){
        SWT_LABEL(s->winners&1u?"YOU WON":"YOU LOST",177);
        SWT_LABEL("Y: GAME HISTORY / TRUE ROLES",192);SWT_LABEL("B: RETURN TO RPG",211);
    }else if(w->say_seat!=MP_NONE&&w->now<w->say_until){
        snprintf(line,sizeof(line),"%s says:",s->seat[w->say_seat].name);SWT_LABEL(line,172);
        swt_wrap(pixels,pitch,format,w->say,182,3,ink);SWT_LABEL("A: NEXT   Y: JOURNAL",213);
    }else{
        snprintf(line,sizeof(line),"Your role: %s",mp_sh_roles[s->mind[0].role].name);SWT_LABEL(line,173);
        if(near!=MP_NONE){mpw_tag(w,near,line,sizeof(line));SWT_LABEL(line,185);}
        else SWT_LABEL("Walk up to a resident",185);
        if(mpw_player_turn(w)&&s->wait_kind==MP_ASK_NIGHT&&(s->mind[0].role==SH_SURVIVOR||s->mind[0].role==SH_SHAMAN))
            SWT_LABEL("X: PROTECT YOURSELF",196);
        SWT_LABEL("A: TALK   Y: JOURNAL   START: PAUSE",212);
    }
    video(pixels,256,224,pitch);
#undef SWT_RECT
#undef SWT_LABEL
}
#endif
