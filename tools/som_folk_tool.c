/* The core's own code for tools/som_world.py: who is where, and what somebody
 * would say. The pack comes on standard input. */
#include "src/som_folk.h"
static FkWorld w;static char text[FK_TEXT];
static void show(const FkBox *b){
    printf("  +%.*s+\n",(int)FK_COLS+2,"--------------------------------");
    char line[FK_PAGE+8];snprintf(line,sizeof(line),"%s",b->text);
    for(char *l=strtok(line,"|");l;l=strtok(NULL,"|")){for(char *c=l;*c;c++)if(*c==1)*c='@';printf("  | %-*s |\n",(int)FK_COLS,l);}
    if(b->options){printf("  | ");for(unsigned i=0;i<b->options;i++)printf("[%s] ",b->option[i]);printf("\n");}
}
int main(int n,char **a){
    const size_t got=fread(text,1,sizeof(text)-1u,stdin);text[got]=0;fk_reset(&w.s);
    if(!fk_parse(&w.p,text)||w.p.errors){fprintf(stderr,"%s\n",w.p.note);return 1;}
    if(n>3&&!strcmp(a[1],"who")){
        const int only=atoi(a[3]);
        for(unsigned h=only<0?0u:(unsigned)only;h<(only<0?24u:(unsigned)only+1u);h+=only<0?4u:1u){
            printf("%02u:00\n",h);
            for(unsigned t=0;t<w.p.towns;t++){
                if(strcmp(a[2],"-")&&strcmp(a[2],fk_s(&w.p,w.p.town[t].id)))continue;
                for(unsigned i=0;i<w.p.folks;i++){const FkFolk *f=&w.p.folk[i];if(f->town!=t)continue;const unsigned at=fk_whereabouts(&w.p,f,h);
                    if(at<w.p.places)printf("  %-24s %-12s %-20s map %3u  %2u,%2u  %s%s\n",fk_s(&w.p,f->id),fk_s(&w.p,f->name),fk_s(&w.p,w.p.job[f->job].name),w.p.place[at].map,w.p.place[at].x,w.p.place[at].y,
                        fk_s(&w.p,w.p.place[at].name),f->native_n?"":"  (resident)");}
            }
        }
        return 0;
    }
    if(n>3&&!strcmp(a[1],"talk")){
        const unsigned who=fk_folk(&w.p,a[2]);if(who==FK_NONE){fprintf(stderr,"nobody is %s\n",a[2]);return 1;}
        static uint8_t flags[256];FkNow now={0};now.flags=flags;now.gold=500;now.clock=((unsigned)atoi(a[3])+16u)%24u*FK_HOUR;snprintf(now.news,sizeof(now.news),"Gruk is dead. Nobody misses him.");
        for(int i=4;i<n;i++){int v=0;const char *e=strchr(a[i],'=');if(e)v=atoi(e+1);
            if(!strncmp(a[i],"relationship=",13))w.s.mem[who].rel=(int8_t)v;else if(!strncmp(a[i],"met=",4))w.s.mem[who].met=(uint8_t)v;
            else if(!strncmp(a[i],"hired=",6)&&w.p.folk[who].hires<w.p.jobs){FkWork *k=fk_work(&w,fk_hash(fk_s(&w.p,w.p.job[w.p.folk[who].hires].id)),1);k->on=v!=0;k->steady=v>1;k->boss=w.p.folk[who].key;}
            else if(!strncmp(a[i],"rank=",5)&&w.p.folk[who].hires<w.p.jobs)fk_work(&w,fk_hash(fk_s(&w.p,w.p.job[w.p.folk[who].hires].id)),1)->rank=(uint8_t)v;
            else{fprintf(stderr,"%s: only relationship, met, hired and rank\n",a[i]);return 1;}}
        const FkState was=w.s;
        for(unsigned t=0;t<=FK_T_HAND;t++){
            w.s=was;const unsigned node=fk_pick(&w,who,&now,t,0);if(node==FK_NONE)continue;
            printf("%s: %s\n",fk_topic_names[t],fk_s(&w.p,w.p.node[node].id));
            memset(&w.t,0,sizeof(w.t));w.t.folk=(uint16_t)who;fk_go(&w,&now,node);
            for(unsigned i=0;i<8u;i++){FkBox b;const unsigned before=w.t.stage;fk_box(&w,&now,&b);if(b.kind==FK_B_END||(b.kind==FK_B_MENU&&w.t.stage==FK_S_TOPICS))break;show(&b);(void)before;if(b.kind==FK_B_MENU)break;}
        }
        return 0;
    }
    return 2;
}
