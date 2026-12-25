/* Townsfolk with looks of their own, on the picture. Part of som_ai_proxy.c.
 * Every villager's sprite is found in the shown OAM, dressed once per distinct
 * picture (som_npc_look.h) and painted where the game's own colour shows.
 * FLXTR_SOM_NPC_LOOKS=0 turns it off. */
#include "som_npc_look.h"
#define SOM_NPC_PIECES 10u
#define SOM_NPC_WAYS 6u
typedef struct {
    unsigned count;uint32_t id;uint8_t kind,view;int8_t party;
    uint8_t key[SOM_NPC_PIECES*(4u+128u)],pal[32];
    int8_t dx,dy;                         /* the canvas from the front piece */
    SomNpcFrame frame;
} SomNpcKept;
static struct { SomNpcKept way[SOM_NPC_WAYS];unsigned next; } npc_kept[12];
static unsigned long npc_look_hits,npc_look_misses,npc_look_drawn;
static int npc_looks_on=-1;
static void som_npc_looks_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,const uint8_t *ram,
                               const uint8_t *oam,const uint8_t *vram,const uint8_t *depth,unsigned depth_pitch){
    if(npc_looks_on<0){const char *e=getenv("FLXTR_SOM_NPC_LOOKS");npc_looks_on=!e||strcmp(e,"0");}
    if(!npc_looks_on||!pixels||!ram||!oam||!vram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu)return;
    if(mode_state.mode==SOM_MODE_SPY||mode_state.mode==SOM_MODE_ARENA)return;   /* there a uniform tells who is who */
    const unsigned map=som_word(ram+0xDCu)&0x1FFu;
    struct { unsigned slot,pal;int x,y; } who[9];unsigned n=0;
    for(unsigned slot=3;slot<12u;slot++){
        const uint8_t *o=ram+0xE000u+0x200u*slot;
        if(o[0]!=1u||!som_npc_kind(o[0x3Du]))continue;
        const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
        const int x=(int16_t)(som_word(o+2)-som_word(ram+cam)),y=(int16_t)(som_word(o+4)-som_word(ram+cam+2u));
        if(x<-24||x>280||y<-16||y>264)continue;
        who[n].slot=slot;who[n].pal=(o[0x8B]>>1)&7u;who[n].x=x;who[n++].y=y;
    }
    if(!n)return;
    som_look_load(0);
    uint8_t piece[9][SOM_NPC_PIECES],pieces[9]={0};
    for(unsigned j=0;j<128u;j++){                             /* whose piece: the nearest villager wearing that palette */
        const uint8_t *e=oam+4u*j;const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u,pal=(e[3]>>1)&7u;
        if((hb&2u)||e[1]>=0xE0u)continue;
        int x=e[0]+256*(int)(hb&1u);if(x>=256)x-=512;
        int best=-1,far=0;
        for(unsigned i=0;i<n;i++)if(who[i].pal==pal){
            const int ax=abs(x+8-who[i].x),dy=(int)e[1]+16-who[i].y,d=ax*2+abs(dy);
            if(ax>20||dy>10||dy<-34)continue;
            if(best<0||d<far){best=(int)i;far=d;}
        }
        if(best>=0&&pieces[best]<SOM_NPC_PIECES)piece[best][pieces[best]++]=(uint8_t)j;
    }
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u,bpp=pixel_format==1?4u:2u;
    for(unsigned i=0;i<n;i++){
        if(!pieces[i])continue;
        const uint8_t *o=ram+0xE000u+0x200u*who[i].slot,*front=oam+4u*piece[i][0];
        int fx=front[0]+256*(int)((oam[512u+piece[i][0]/4u]>>(2u*(piece[i][0]%4u)))&1u);if(fx>=256)fx-=512;
        const int fy=front[1];
        const unsigned kind=o[0x3Du],view=som_rig_hint(o[0x10]);
        const uint32_t id=sc_id(map,som_word(o+0x34u)>>4,kind);
        const ScPerson *met=sc_find(&society,id);const int8_t party=met?met->party:0;
        const uint8_t *pal=ram+0xDE00u+(128u+who[i].pal*16u)*2u;
        uint8_t key[sizeof(npc_kept[0].way[0].key)];
        memset(key,0,sizeof(key));
        for(unsigned k=0;k<pieces[i];k++){
            const uint8_t *e=oam+4u*piece[i][k];uint8_t *q=key+132u*k;
            int x=e[0]+256*(int)((oam[512u+piece[i][k]/4u]>>(2u*(piece[i][k]%4u)))&1u);if(x>=256)x-=512;
            q[0]=(uint8_t)(x-fx);q[1]=(uint8_t)(e[1]-fy);q[2]=(uint8_t)(e[3]&0xC1u);
            const unsigned tile=e[2]|((unsigned)(e[3]&1u)<<8);
            for(unsigned t=0;t<4u;t++)memcpy(q+4u+32u*t,som_armour_row(vram,tile,t&1u,t&2u?8u:0u),32u);
        }
        SomNpcKept *kept=NULL;
        for(unsigned w=0;w<SOM_NPC_WAYS&&!kept;w++){
            SomNpcKept *q=&npc_kept[who[i].slot].way[w];
            if(q->count==pieces[i]&&q->id==id&&q->kind==kind&&q->view==view&&q->party==party&&!memcmp(q->key,key,132u*pieces[i])&&!memcmp(q->pal,pal,32u))kept=q;
        }
        if(kept)npc_look_hits++;
        else{
            npc_look_misses++;
            kept=&npc_kept[who[i].slot].way[npc_kept[who[i].slot].next++%SOM_NPC_WAYS];
            kept->count=pieces[i];kept->id=id;kept->kind=(uint8_t)kind;kept->view=(uint8_t)view;kept->party=party;
            memcpy(kept->key,key,sizeof(key));memcpy(kept->pal,pal,32u);kept->frame.n=0;
            int l=127,t=127,r=-127,b=-127;
            for(unsigned k=0;k<pieces[i];k++){
                const int x=(int8_t)key[132u*k],y=(int8_t)key[132u*k+1u];
                l=x<l?x:l;t=y<t?y:t;r=x+16>r?x+16:r;b=y+16>b?y+16:b;
            }
            kept->dx=(int8_t)l;kept->dy=(int8_t)t;
            if(r-l<=SOM_RIG_BOX&&b-t<=SOM_RIG_BOX){
                static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];memset(img,0,sizeof(img));
                for(unsigned k=pieces[i];k-->0u;){                   /* lower entries on top */
                    const uint8_t *q=key+132u*k;const int x=(int8_t)q[0]-l,y=(int8_t)q[1]-t;
                    const unsigned hf=q[2]>>6&1u,vf=q[2]>>7&1u;
                    for(unsigned py=0;py<16u;py++)for(unsigned px=0;px<16u;px++){
                        const unsigned u=hf?15u-px:px,v=vf?15u-py:py;
                        const uint8_t *d=q+4u+32u*((v>>3)*2u+(u>>3))+2u*(v&7u);const unsigned s=7u-(u&7u);
                        const unsigned c=(d[0]>>s&1u)|(d[1]>>s&1u)<<1|(d[16]>>s&1u)<<2|(d[17]>>s&1u)<<3;
                        if(c)img[y+(int)py][x+(int)px]=(uint8_t)c;
                    }
                }
                MpTraits traits;sc_traits(id,&traits);
                SomNpcPerson person;som_npc_person(id,kind,mp_tr(&traits,MP_T_CONFIDENCE),party,&look_lib,&person);
                som_npc_dress((const uint8_t(*)[SOM_RIG_BOX])img,pal,kind,view,0u,&person,&look_lib,&kept->frame);
            }
        }
        const SomNpcFrame *f=&kept->frame;
        if(!f->n)continue;
        const int x0=fx+kept->dx,y0=fy+kept->dy,cx=x0-8,cy=y0-8;
        /* what the game's colours look like on the screen now: the most common one of each */
        uint32_t cand[16][3];uint16_t votes[16][3];memset(votes,0,sizeof(votes));
        for(unsigned k=0;k<f->n;k++){
            const SomNpcPixel *p=&f->px[k];const int ox=x0+p->x,oy=y0+p->y;
            if(!p->native||ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
            uint32_t v=0;memcpy(&v,pixels+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);
            unsigned q=0;while(q<3u&&votes[p->native][q]&&cand[p->native][q]!=v)q++;
            if(q<3u){cand[p->native][q]=v;votes[p->native][q]++;}
        }
        uint32_t screen[16]={0};uint8_t known[16]={0};
        for(unsigned c=1;c<16u;c++){
            unsigned q=votes[c][1]>votes[c][0]?1u:0u;if(votes[c][2]>votes[c][q])q=2u;
            if(votes[c][q]){screen[c]=cand[c][q];known[c]=votes[c][q]>=2u;}
        }
        unsigned lit[3];som_look_light(pixel_format,pal,screen,known,lit);
        static uint8_t cover[SOM_ARMOUR_COVER][SOM_ARMOUR_COVER];
        const unsigned covered=som_armour_cover_front(oam,vram,piece[i][0],cx,cy,cover);
        const unsigned layer=(32u+(((front[3]>>4)&3u)+1u)*4u)&31u;
        for(unsigned k=0;k<f->n;k++){
            const SomNpcPixel *p=&f->px[k];const int ox=x0+p->x,oy=y0+p->y;
            if(ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
            if(p->native){
                uint32_t v=0;memcpy(&v,pixels+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);
                if(!known[p->native]||v!=screen[p->native])continue;
            }else if(depth&&(depth[(size_t)oy*depth_pitch+(size_t)ox]&31u)>layer)continue;
            if(covered&&ox-cx>=0&&oy-cy>=0&&ox-cx<SOM_ARMOUR_COVER&&oy-cy<SOM_ARMOUR_COVER&&cover[oy-cy][ox-cx])continue;
            unsigned c[3]={p->r*lit[0]>>8,p->g*lit[1]>>8,p->b*lit[2]>>8};
            for(unsigned q=0;q<3u;q++)if(c[q]>255u)c[q]=255u;
            som_overlay_fill(pixels,pitch,pixel_format,(unsigned)ox*sx,(unsigned)oy*sy,sx,sy,som_overlay_color(pixel_format,c[0],c[1],c[2]));
            npc_look_drawn++;
        }
    }
}
/* What the party is about to do decides which outfit it wears
 * (som_wardrobe.h). A fight's clothes stay on for five seconds after it. */
static void som_look_occasion_frame(void){
    static unsigned long fought;
    const uint8_t *ram=game_loaded&&on_turbo?som_live_wram():NULL;
    int any=0;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)for(unsigned o=1;o<SOM_WD_COUNT;o++)any|=look_wardrobe[who].d[o].set;
    if(!ram||(!any&&!look_first&&!look_second)||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu)return;
    const int town=!(ram[0xEDu]&0x80u);
    if(!town){
        const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
        for(unsigned slot=3;slot<12u;slot++){
            const uint8_t *o=ram+0xE000u+0x200u*slot;
            if(som_monster_live(o)&&abs((int)som_word(o+2)-(int)som_word(h+2))<=112&&abs((int)som_word(o+4)-(int)som_word(h+4))<=96){fought=frame_number+300ul;break;}
        }
    }
    const int fight=!town&&frame_number<fought;
    unsigned place=town?SOM_WD_TOWN:SOM_WD_ALWAYS;
    switch(mode_state.phase!=SOM_MODE_IDLE?mode_state.mode:SOM_MODE_NONE){
    case SOM_MODE_ARENA:case SOM_MODE_LISTS:place=SOM_WD_ARENA;break;
    case SOM_MODE_SPY:case SOM_MODE_MANAPLAY:place=SOM_WD_NIGHT;break;
    case SOM_MODE_INTRIGUE:place=SOM_WD_COURT;break;
    case SOM_MODE_REGION:case SOM_MODE_EXPEDITION:place=SOM_WD_WILDS;break;
    default:break;
    }
    const unsigned first=fight&&place!=SOM_WD_ARENA&&place!=SOM_WD_NIGHT?SOM_WD_COMBAT:place,second=first==SOM_WD_COMBAT?place:SOM_WD_ALWAYS;
    if(first==look_first&&second==look_second)return;
    look_first=(uint8_t)first;look_second=(uint8_t)second;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const unsigned was=look_wearing[who];som_look_dressed(who);
        if(was!=look_wearing[who])fprintf(stderr,"[som-ai] LOOKS %s changes to the %s outfit\n",som_party_names[who],som_wardrobe_names[look_wearing[who]]);
    }
}
/* Tests: "npc_looks": who stands here and what they wear. */
static int som_npc_looks_show(void){
    const uint8_t *ram=som_live_wram();if(!ram)return 0;
    const unsigned map=som_word(ram+0xDCu)&0x1FFu;
    for(unsigned slot=3;slot<12u;slot++){
        const uint8_t *o=ram+0xE000u+0x200u*slot;const unsigned kind=o[0x3Du];
        if(o[0]!=1u||!som_npc_kind(kind))continue;
        const uint32_t id=sc_id(map,som_word(o+0x34u)>>4,kind);
        MpTraits t;sc_traits(id,&t);const ScPerson *met=sc_find(&society,id);
        SomNpcPerson p;som_npc_person(id,kind,mp_tr(&t,MP_T_CONFIDENCE),met?met->party:0,&look_lib,&p);
        fprintf(stderr,"[som-ai] PERSON slot %u %s kind %02X hair %02X%02X%02X cloth %02X%02X%02X %02X%02X%02X",slot,sc_name(id),kind,
                p.hair.r,p.hair.g,p.hair.b,p.cloth[0].r,p.cloth[0].g,p.cloth[0].b,p.cloth[1].r,p.cloth[1].g,p.cloth[1].b);
        for(unsigned s=0;s<SOM_LS_COUNT;s++)if(p.look.item[s].id[0])fprintf(stderr," %s",p.look.item[s].id);
        fputc('\n',stderr);
    }
    fprintf(stderr,"[som-ai] PEOPLE looks: %lu pixels, %lu pictures kept, %lu made\n",npc_look_drawn,npc_look_hits,npc_look_misses);
    return 1;
}
