/* The generals' words and outcomes (src/som_parley.h). */
#include <assert.h>
#include "../src/som_manaplay_invite.h"
#include "../src/som_parley.h"
static int shown(const char *t){char c[128];snprintf(c,sizeof(c),"%s",t);mp_invite_clean(c);return !strcmp(c,t)&&!strpbrk(t,"0123456789")&&!strstr(t,"  ");}
int main(void){
    unsigned outcomes=0,tempers=0;
    for(unsigned f=0;f<SOM_FAC_COUNT;f++)for(uint32_t id=1;id<40u;id++)for(unsigned gen=0;gen<2u;gen++){
        SomGeneral g;memset(&g,0,sizeof(g));g.id=id*2654435761u|1u;g.faction=f;g.gen=gen;g.rank=1;g.nemesis=-1;g.by=3;g.slain_with=8;
        som_eco_general_name(f,g.id,gen,7u,g.name,sizeof(g.name),g.title,sizeof(g.title));som_gen_upper(g.name);
        SomGeneral other=g;other.id^=0x100u;other.faction=som_par_rival(f);other.status=SOM_GEN_DEAD;
        const SomGeneral all[2]={g,other};SomParFacts x;
        som_par_facts(&x,all,2u,&g,7u);x.standing=3;assert(x.rival[0]&&(!gen||x.before[0]));
        tempers|=1u<<som_par_temper(&g);
        /* every state of memory: text the font can show, that fits its box */
        for(unsigned m=0;m<9u;m++){
            SomGeneral a=g;SomParFacts y=x;
            if(m==1)a.broken=1;
            if(m==2)a.spared=1;
            if(m==3)a.truces=1;
            if(m==4)a.wins=1;
            if(m==5){a.defeats=1;a.nemesis=6;a.by=2;}
            if(m==6)a.slain_with=6;
            if(m==7){a.met=1;a.habit[1][m]=200;}
            if(m==8){memset(&y,0,sizeof(y));y.lost=2;}
            char t[100];som_par_greeting(&a,&y,t,sizeof(t));assert(shown(t)&&strlen(t)<96u);
            MpInvite n;assert(mp_note_build(&n,t,0u));
            for(int yield=0;yield<2;yield++){
                char q[70];uint8_t act[4];const char *label[4];MpMenuScript s;
                a.relation=(int8_t)(m%2u?3:0);
                const unsigned c=som_par_question(&a,yield,q,sizeof(q),act);
                for(unsigned i=0;i<c;i++)label[i]=som_par_choice_names[act[i]];
                assert(shown(q)&&mp_menu_build(&s,q,label,c));
            }
            for(unsigned c=0;c<SOM_PAR_CHOICES;c++)for(unsigned roll=0;roll<4u;roll++){
                SomGeneral b=a;char r[100];const unsigned o=som_par_resolve(&b,&y,c,roll,55u,r,sizeof(r));
                assert(shown(r)&&strlen(r)<96u&&b.met&&b.last==o&&b.relation>=-4&&b.relation<=4);
                outcomes|=1u<<o;
                char text[1024];SomGeneral back[1];som_gen_format(&b,1u,text,sizeof(text));     /* the memory survives a save */
                assert(som_gen_parse(text,back,1u)==1&&back[0].met==b.met&&back[0].relation==b.relation&&back[0].truces==b.truces&&
                       back[0].spared==b.spared&&back[0].last==b.last&&back[0].by==b.by&&back[0].slain_with==b.slain_with&&
                       back[0].talked_at==55u&&!strcmp(back[0].name,b.name));
            }
        }
        for(unsigned c=0;c<SOM_CRY_COUNT;c++)for(unsigned r=0;r<3u;r++)assert(strlen(som_par_cry(&g,c,r))&&strlen(som_par_cry(&g,c,r))<=26u);
    }
    for(unsigned id=1;id<200u;id++){                       /* orders, answers and camp talk: short, whole, no loose '%' */
        SomGeneral c;memset(&c,0,sizeof(c));c.id=id*77u;c.faction=id%SOM_FAC_COUNT;c.nemesis=(int)(id%9u)-1;c.encounters=id&1u;
        c.wins=id%5u==0;c.spared=id%7u==0;c.broken=id%11u==0;
        SomParFacts y;memset(&y,0,sizeof(y));y.lost=id%13u==0;if(id%3u==0)snprintf(y.before,sizeof(y.before),"Ashen Bone");if(id%4u==0)snprintf(y.rival,sizeof(y.rival),"Ashen Bone");
        char o[60];
        for(unsigned k=0;k<SOM_CALL_COUNT;k++)for(unsigned q=0;q<3u;q++){
            som_par_call(&c,k,"Weaponmaster",q,o,sizeof(o));assert(strlen(o)>3u&&strlen(o)<=40u&&!strchr(o,'%'));
            assert(strlen(som_par_reply(&c,k,q==0,q))<=22u);
        }
        for(unsigned q=0;q<4u;q++){const unsigned who=som_par_camp_talk(&c,&y,q,o,sizeof(o));
            assert(who==(q==1u?2u:q<3u?1u:0u)&&(!who||(strlen(o)>4u&&strlen(o)<=48u&&!strchr(o,'%'))));}
    }
    assert(outcomes==0x3Fu&&tempers==0x3Fu);
    /* a kept word counts, a broken one is not forgotten */
    SomGeneral g;memset(&g,0,sizeof(g));g.id=9;g.rank=1;g.nemesis=-1;SomParFacts x;memset(&x,0,sizeof(x));x.standing=1;char r[100];
    assert(som_par_wants_talk(&g,0));
    som_par_resolve(&g,&x,SOM_PAR_SPARE,0,1000u,r,sizeof(r));assert(som_par_at_peace(&g)&&!som_par_wants_talk(&g,1000u)&&som_par_wants_talk(&g,1000u+SOM_PAR_AGAIN));
    const int trust=som_par_trust(&g,&x);som_par_betrayed(&g);assert(!som_par_at_peace(&g)&&som_par_trust(&g,&x)<trust-3);
    /* a version 4 file opens: no memory of words, everything else kept */
    SomGeneral b[1];assert(som_gen_parse("SOMGENERALS 4\nC 90\n14 23 2 1 0 0 0 0 0 0 0 0 0 0 0 1 eEC286001.1.0.0.0.0 t0.0.0.0.0.0 OLD|ONE\n",b,1u)==1);
    assert(!b[0].met&&b[0].by==3&&b[0].slain_with==8&&b[0].rank==2&&!strcmp(b[0].title,"ONE"));
    int found=0;assert(som_gen_parse_clock("SOMGENERALS 4\nC 90\n",&found)==90u&&found);
    puts("PASS parley: words, choices, outcomes, memory");
    return 0;
}
