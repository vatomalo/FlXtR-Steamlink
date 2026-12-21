#ifndef FLXTR_SOM_SHADOW_UI_H
#define FLXTR_SOM_SHADOW_UI_H

static void sa_draw(const SaSession *s,unsigned action,unsigned selection,int journal,int paused,unsigned replay,
                    const char *intro_host,unsigned intro_page,int format,retro_video_refresh_t video){
    if(!video)return;
    static uint32_t buffer[256*224];
    uint8_t *pixels=(uint8_t*)buffer;
    const size_t pitch=256u*(format==1?4u:2u);
    const uint32_t ink=som_overlay_color(format,239,234,205);
#define SA_RECT(x,y,w,h,r,g,b) som_overlay_fill(pixels,pitch,format,x,y,w,h,som_overlay_color(format,r,g,b))
#define SA_LABEL(text,y) som_overlay_label(pixels,256,224,pitch,format,text,128,y,1,ink)
    SA_RECT(0,0,256,224,19,22,35);
    SA_LABEL("SHADOW RIVALRY",8);
    char line[44];
    snprintf(line,sizeof(line),"CITY %03X PEOPLE %u SEALS %u/3",s->city_map,s->town_count,sa_have(s,0));
    SA_LABEL(line,21);
    snprintf(line,sizeof(line),"%u:%02u  WFC COPY",(s->limit-s->ticks)/3600u,((s->limit-s->ticks)/60u)%60u);
    SA_LABEL(line,29);
    for(unsigned y=0;y<SA_H;y++)for(unsigned x=0;x<SA_W;x++){
        const unsigned t=s->city_tiles[y][x];
        if(t==SA_CITY_STREET)SA_RECT(8+x*12,34+y*12,11,11,66,63,83);
        else if(t==SA_CITY_PLAZA)SA_RECT(8+x*12,34+y*12,11,11,111,101,82);
        else if(t==SA_CITY_PARK)SA_RECT(8+x*12,34+y*12,11,11,52,92,63);
        else SA_RECT(8+x*12,34+y*12,12,12,49,42,61);
    }
    for(unsigned i=0;i<2;i++)SA_RECT(9+sa_exits[i].x*12,35+sa_exits[i].y*12,9,9,59,157,105);
    for(unsigned i=0;i<SA_BOXES;i++){
        unsigned x=10+sa_boxes[i].x*12,y=36+sa_boxes[i].y*12;
        SA_RECT(x,y,8,7,174,125,72);
        if(s->agent[0].suspicious&(1u<<i))SA_RECT(x+3,y,2,6,255,80,85);
    }
    for(unsigned i=0;i<SA_ITEMS;i++)if(s->item[i].place==SA_GROUND)
        SA_RECT(12+s->item[i].ground.x*12,38+s->item[i].ground.y*12,4,4,245,211,108);
    for(unsigned i=0;i<s->town_count;i++){
        const SaTownPerson *p=&s->townspeople[i];
        const unsigned x=11+p->pos.x*12,y=37+p->pos.y*12;
        SA_RECT(x,y,6,7,p->talked?106:185,p->talked?183:157,207);
        SA_RECT(x+1,y,4,2,246,224,190);
    }
    for(unsigned i=0;i<SA_AGENTS;i++){
        const SaAgent *a=&s->agent[i];
        if(i&&!s->result&&!sa_city_visible(s,s->agent[0].pos,a->pos))continue;
        SA_RECT(10+a->pos.x*12,35+a->pos.y*12,7,9,i?226:67,i?94:204,a->stun?245:172);
        SA_RECT(11+a->pos.x*12,36+a->pos.y*12,5,3,243,214,182);
    }
    if(intro_page){
        SA_RECT(16,146,224,64,25,28,48);
        if(intro_page==1){
            snprintf(line,sizeof(line),"%s INVITES YOU IN",intro_host?intro_host:"THE SHOPKEEPER");
            SA_LABEL(line,154);
            SA_LABEL("A SHADOW TOWN OF THIS PLACE",169);
            SA_LABEL("A: CONTINUE",195);
        }else if(intro_page==2){
            SA_LABEL("THE TOWN FOLLOWS THE SAME STREETS",154);
            SA_LABEL("AND PEOPLE YOU LEFT BEHIND",169);
            SA_LABEL("A: CONTINUE",195);
        }else{
            SA_LABEL("FIND THREE SEALS AND ESCAPE",154);
            SA_LABEL("A: BEGIN",195);
        }
        video(pixels,256,224,pitch);
        return;
    }
    if(s->result||journal||paused){
        SA_RECT(23,58,210,111,26,28,50);
        if(s->result){
            SA_LABEL(s->result==1?"YOU WIN":s->result==2?"RIVAL WINS":"DRAW",68);
            for(unsigned i=0;i<SA_ITEMS;i++){
                snprintf(line,sizeof(line),"%s STARTED IN BOX %u",sa_item_names[i],s->original[i]+1u);
                SA_LABEL(line,88+14*i);
            }
            if(replay<s->event_count){
                const SaEvent *e=&s->events[replay];
                if(e->action==SA_EVENT_END)snprintf(line,sizeof(line),"%u / %u  MATCH ENDED",replay+1u,s->event_count);
                else{
                    const char *event=e->action<8?sa_actions[e->action]:e->action==SA_FOUND?"RECOVERED ITEM":"TRAP TRIGGERED";
                    snprintf(line,sizeof(line),"%u / %u  AGENT %u %s %u",replay+1u,s->event_count,e->who+1u,event,e->box+1u);
                }
                SA_LABEL(line,138);
            }
        }else if(paused)SA_LABEL("PAUSED / START TO RESUME",87);
        else{
            SA_LABEL("PRIVATE INVENTORY",68);
            for(unsigned i=0;i<SA_ITEMS;i++)if(s->item[i].place==SA_CARRIED&&s->item[i].owner==0)
                {SA_LABEL(sa_item_names[i],92+14*i);}
        }
    }
    if(s->result||paused)SA_LABEL(s->result?"L R REVIEW ACTIONS / B RETURN TO RPG":"B RETURN TO RPG",204);
    else{
        snprintf(line,sizeof(line),"%s  SLOT %u  KITS %u",sa_actions[action],selection+1u,s->agent[0].kits);
        SA_LABEL(sa_exit_ready(s,0)?"HOLD A TO EXTRACT":s->agent[0].stun?"STUNNED":line,194);
        SA_LABEL("A ACT / L R ACTION / X SLOT / Y JOURNAL",205);
    }
    video(pixels,256,224,pitch);
#undef SA_RECT
#undef SA_LABEL
}
#endif
