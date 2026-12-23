/* The record of Shadows rounds: counts, reward, file, pages, level, pace. */
#include <assert.h>
#include <stdlib.h>
#include "../src/som_shadow_record.h"
#include "../src/som_manaplay_invite.h"

static unsigned play(MpWorld *w,const SomShadowRecord *r,uint64_t seed,unsigned people){
    const uint8_t npc[9]={3,4,5,6,7,8,9,10,11};const char *const heroes[3]={"Boy","Girl","Sprite"};
    assert(mpw_begin(w,503,0,7u,npc,people,heroes,"",0,ssr_difficulty(r),seed));
    ssr_opening(r,w);
    assert(w->nnote<=MPW_NOTES);
    unsigned frames=0;MpRng rng={seed+9u};
    while(mpw_tick(w)&&frames++<900000u){
        while(w->nnote){MpInvite n;assert(mp_note_build(&n,w->note[0],0u));
            memmove(w->note,w->note+1,sizeof(w->note[0])*(MPW_NOTES-1u));w->nnote--;}
        if(frames%151u==0u){
            const unsigned who=1u+mp_rng_below(&rng,w->s.n-1u);char prompt[96];const char *label[MPW_OPTS];uint8_t act[MPW_OPTS];
            const unsigned n=mpw_menu(w,who,prompt,sizeof(prompt),label,act);
            if(n)mpw_choose(w,who,act[mp_rng_below(&rng,n)]);
        }
    }
    assert(!w->active&&w->s.done);
    return frames;
}
/* The player: never dead by night, always time to look and to watch, and
 * answers on being asked. */
static void test_player_time(void){
    static MpWorld w;const char *const h[3]={"Boy","Girl","Sprite"};const uint8_t npc[5]={3,4,5,6,7};
    unsigned attacked=0,lynched=0,looks=0,rests=0,answers=0,refused=0,days=0;
    for(unsigned g=0;g<200u;g++){
        assert(mpw_begin(&w,503,0,7u,npc,5,h,"",0,g%3u,5000u+g));
        unsigned frames=0,look_day=0,rest_night=0;w.by_house=3;
        while(mpw_tick(&w)&&frames++<900000u){
            w.nnote=0;
            if(w.look_left&&look_day!=w.look_day){
                look_day=w.look_day;looks++;
                assert(mpw_seconds_left(&w)>=119u&&w.s.pub.phase==MP_PH_DISCUSS&&w.s.pub.alive[0]);
                for(unsigned i=3;i<w.s.n;i++)if(w.s.pub.alive[i])for(unsigned q=MPW_A_WHERE;q<=MPW_A_WORK;q++){
                    char prompt[96];const char *label[MPW_OPTS];uint8_t act[MPW_OPTS];
                    assert(mpw_menu(&w,i,prompt,sizeof(prompt),label,act)==4u);
                    const unsigned before=w.s.pub.nst;w.nnote=0;mpw_choose(&w,i,q);
                    if(w.s.pub.nst>before){answers++;assert(w.s.pub.st[before].speaker==i);}else{refused++;assert(w.nnote==1u);}
                    const unsigned again=w.s.pub.nst;w.nnote=0;mpw_choose(&w,i,q);assert(w.s.pub.nst==again&&w.nnote==1u);
                }
                w.nnote=0;if(g&1u)mpw_choose(&w,4,MPW_A_READY);
            }
            if(w.rest_left&&rest_night!=w.rest_night){rest_night=w.rest_night;rests++;assert(w.night&&w.s.pub.alive[0]);}
        }
        assert(w.s.done);days+=w.s.pub.day;
        for(unsigned i=0;i<w.s.pub.nev;i++){const MpEvent *e=&w.s.pub.ev[i];
            if(e->kind==MP_E_DEATH&&e->a==0u){assert(e->c==MP_CAUSE_LYNCH);lynched++;}}
        for(unsigned f=0;f<w.s.mind[0].nfact;f++)attacked+=w.s.mind[0].fact[f].kind==MP_F_ATTACKED;
    }
    assert(attacked&&looks>200u&&rests&&answers>refused);
    printf("PASS player time: 200 rounds, %u days, never dead by night (%u attacks missed), %u voted out, %u mornings, %u nights to watch, %u answers, %u refusals\n",
           days,attacked,lynched,looks,rests,answers,refused);
}
int main(void){
    test_player_time();
    static MpWorld w;SomShadowRecord r,back;ssr_init(&r);
    for(unsigned i=0;i<3u;i++){assert(ssr_lesson(i)&&strlen(ssr_lesson(i))<96u);}
    for(unsigned i=0;i<SH_ROLES;i++)assert(strlen(ssr_role_advice(i))<96u);
    for(unsigned i=0;i<SSR_CHALLENGES;i++)assert(strlen(ssr_challenge[i])<30u);
    /* pace: the same round is longer when calm, shorter when brisk, same end */
    unsigned len[SSR_PACES],end[SSR_PACES];
    for(unsigned p=0;p<SSR_PACES;p++){r.pace=(uint8_t)p;const char *const h[3]={"Boy","Girl","Sprite"};
        const uint8_t npc[5]={3,4,5,6,7};unsigned f=0;
        assert(mpw_begin(&w,503,0,7u,npc,5,h,"",0,1,77));ssr_opening(&r,&w);
        while(mpw_tick(&w)&&f++<900000u)w.nnote=0;
        len[p]=f;end[p]=w.s.winner;}
    assert(len[0]>len[1]&&len[1]>len[2]&&end[0]==end[1]&&end[1]==end[2]);
    ssr_init(&r);
    unsigned most=0;uint32_t paid_once=0;
    for(unsigned i=0;i<60u;i++){
        const unsigned level=ssr_difficulty(&r);
        assert(level==(i<2u?MP_DIFF_BEGINNER:i<6u?MP_DIFF_STANDARD:MP_DIFF_ADVANCED));
        play(&w,&r,1000u+i,3u+i%7u);w.map=(uint16_t)(503u-i%2u*250u);
        const uint32_t before=r.done;uint32_t fresh=0;const unsigned gp=ssr_finish(&r,&w,i%10u,&fresh);
        assert(gp>=50u&&gp<=250u+200u*ssr_bits(fresh)&&!(fresh&before)&&!(fresh&paid_once));
        paid_once|=fresh;if(gp>most)most=gp;
        assert(r.rounds==i+1u&&r.hist[0].role==w.s.truth.role[0]&&r.hist[0].won==(w.s.winners&1u));
    }
    assert(r.nhist==SSR_HISTORY&&r.side_rounds[0]+r.side_rounds[1]+r.side_rounds[2]==60u&&
           r.side_wins[0]+r.side_wins[1]+r.side_wins[2]==r.wins&&(r.done>>SSR_C_LANDS&1u));
    /* the file: exact round trip; a cut or odd one gives a fresh record */
    char text[SSR_TEXT];r.pace=SSR_BRISK;r.level=SSR_LEVEL_STANDARD;r.left=3;
    const size_t n=ssr_write(&r,text,sizeof(text));assert(n&&n<sizeof(text));
    assert(ssr_read(&back,text)&&!memcmp(&back,&r,sizeof(r)));
    SomShadowRecord full=r;                     /* the largest record still fits */
    memset(full.role_rounds,255,sizeof(full.role_rounds));memset(full.role_wins,255,sizeof(full.role_wins));
    full.rounds=full.wins=full.left=4000000000u;full.lands=full.done=~0u;
    for(unsigned i=0;i<SSR_HISTORY;i++)full.hist[i]=(SsrRound){255,255,19,3,1,255,1,255};
    assert(ssr_write(&full,text,sizeof(text)));
    for(size_t cut=0;cut<n-1u;cut++){ssr_write(&r,text,sizeof(text));text[cut]=0;assert(!ssr_read(&back,text)&&back.rounds==0u&&back.pace==SSR_NORMAL);}
    ssr_write(&r,text,sizeof(text));memcpy(strstr(text,"set "),"set 9",5);assert(!ssr_read(&back,text));
    /* map numbers go past 255; the pay stays owed until it is in the purse */
    assert(r.hist[0].map==253u&&r.hist[1].map==503u&&r.owed>5000u);
    r.owed=550u;ssr_write(&r,text,sizeof(text));assert(ssr_read(&back,text)&&back.owed==550u&&back.hist[1].map==503u);
    memcpy(strstr(text,"owed"),"else",4);assert(ssr_read(&back,text)&&!back.owed);          /* unknown lines are passed over: a core from before reads the rest */
    r.owed=0;ssr_write(&r,text,sizeof(text));assert(!strstr(text,"owed"));
    /* the pages */
    MpJournal j={0};char out[MP_UI_LINES][MP_UI_COLS+1u];uint8_t ink[MP_UI_LINES];const uint16_t Y=2,L=1u<<6,R=1u<<7,S=4,A=1u<<8;
    ssr_journal_press(&r,&j,&w,Y);assert(j.truth&&!j.record);
    ssr_journal_press(&r,&j,&w,Y);assert(j.record);
    assert(ssr_journal_lines(&r,&j,&w,"0.9.0-alpha.1+0123456789ab",out,ink)==MP_UI_LINES&&strstr(out[0],"RECORD")&&strstr(out[1],"brisk"));
    assert(ssr_journal_press(&r,&j,&w,R)==0&&ssr_journal_press(&r,&j,&w,L)==2&&r.pace==SSR_NORMAL);
    assert(ssr_journal_press(&r,&j,&w,S)==2&&r.level==SSR_LEVEL_ADVANCED&&ssr_difficulty(&r)==MP_DIFF_ADVANCED);
    for(unsigned i=0;i<60u;i++)ssr_journal_press(&r,&j,&w,1u<<5);
    ssr_journal_lines(&r,&j,&w,"0.9.0-alpha.1+0123456789ab",out,ink);for(unsigned i=0;i<MP_UI_LINES;i++)assert(strlen(out[i])<=32u);
    assert(ssr_journal_press(&r,&j,&w,Y)==0&&!j.record&&!j.truth&&ssr_journal_press(&r,&j,&w,A)==1);
    printf("PASS shadow record: 60 rounds, %lu won, best pay %u GP, calm/normal/brisk %u/%u/%u s, file %u bytes\n",
           (unsigned long)r.wins,most,len[0]/60u,len[1]/60u,len[2]/60u,(unsigned)n);
    return 0;
}
