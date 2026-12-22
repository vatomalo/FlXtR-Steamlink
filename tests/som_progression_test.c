/* Progression model (roadmap B6 + class commitment, docs/SOM-PROGRESSION.md):
 * per-hero commitments, migration of older records, respec, the menu's
 * confirmation, the AI's compliance (order stepping), the record's commit1
 * line, and the anti-farming rules of the XP ledger. Pure headers only. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_progress.h"
#include "../src/som_xp.h"

#define BTN(b) (uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_##b)

static void classless_with_all_open(SomDisciplines *d){
    som_disc_init(d);
    d->classless=1;d->selected=SOM_DISCIPLINE_NONE;
    d->party[0]=d->party[1]=SOM_DISCIPLINE_NONE;
    for(unsigned w=0;w<3u;w++)d->can[w]=0xFFFFu;
    som_commit_fresh(d);
}

static void test_commit_rules(void){
    SomDisciplines d;classless_with_all_open(&d);
    /* every hero begins classless, nothing committed */
    for(unsigned w=0;w<3u;w++)assert(som_commit_count(&d,w)==0&&som_commit_free(&d,w)==SOM_COMMIT_MAX);
    assert(som_commit_has(&d,0,SOM_DISCIPLINE_NONE));             /* the Adventurer is always allowed */
    assert(!som_disc_may_switch(&d,0,0));                         /* unlocked, not committed */
    assert(som_commit_add(&d,0,0)==SOM_COMMIT_OK&&som_commit_add(&d,0,0)==SOM_COMMIT_ALREADY);
    assert(som_commit_add(&d,0,1)==SOM_COMMIT_OK&&som_commit_add(&d,0,3)==SOM_COMMIT_OK);
    assert(som_commit_count(&d,0)==3&&som_commit_add(&d,0,9)==SOM_COMMIT_FULL);
    assert(!som_disc_may_switch(&d,0,9)&&som_disc_may_switch(&d,0,1));
    assert(d.held[0]==((1u<<0)|(1u<<1)|(1u<<3)));                 /* committing counts as held */
    /* per hero, not per party */
    assert(som_commit_count(&d,1)==0&&som_commit_add(&d,1,9)==SOM_COMMIT_OK);
    assert(som_disc_may_switch(&d,1,9)&&!som_disc_may_switch(&d,2,9));
    /* a locked class cannot be committed */
    d.can[2]=0;assert(som_commit_add(&d,2,4)==SOM_COMMIT_LOCKED);
    assert(som_commit_add(&d,3,0)==SOM_COMMIT_BAD&&som_commit_add(&d,0,16)==SOM_COMMIT_BAD);
}

static void test_respec(void){
    SomDisciplines d;classless_with_all_open(&d);
    som_commit_add(&d,0,0);som_commit_add(&d,0,1);som_commit_add(&d,0,2);d.selected=1;
    d.level[0][1]=12;
    assert(som_commit_release(&d,0,1,1)==SOM_COMMIT_COMBAT);       /* not on a combat map */
    assert(som_commit_release(&d,0,5,0)==SOM_COMMIT_NOT);
    assert(som_commit_release(&d,0,1,0)==SOM_COMMIT_OK);
    assert(d.selected==SOM_DISCIPLINE_NONE&&d.respecs[0]==1&&d.sealed[0]==1);
    assert(d.level[0][1]==12);                                          /* levels are kept */
    assert(som_commit_count(&d,0)==2&&som_commit_free(&d,0)==0);
    assert(som_commit_add(&d,0,9)==SOM_COMMIT_SEALED);               /* no free cycling */
    som_commit_saved(&d);                                            /* the inn */
    assert(som_commit_free(&d,0)==1&&som_commit_add(&d,0,9)==SOM_COMMIT_OK);
    /* the girl's release puts her classless */
    som_commit_add(&d,1,4);d.party[0]=4;
    assert(som_commit_release(&d,1,4,0)==SOM_COMMIT_OK&&d.party[0]==SOM_DISCIPLINE_NONE);
}

static void test_migration(void){
    /* an older classless save: the class worn first, then held ones by level */
    SomDisciplines d;som_disc_init(&d);
    d.classless=1;d.selected=3;
    d.held[0]=(1u<<3)|(1u<<0)|(1u<<1)|(1u<<9)|(1u<<11);
    d.level[0][0]=4;d.level[0][1]=9;d.level[0][9]=9;d.experience[0][9]=50;d.experience[0][1]=10;d.level[0][11]=2;
    d.party[0]=4;d.held[1]=1u<<4;d.party[1]=SOM_DISCIPLINE_NONE;
    assert(!d.commit_set);
    assert(som_commit_migrate(&d)==3u+1u);
    assert(d.commit_set&&d.migrated);
    assert(d.committed[0]==((1u<<3)|(1u<<9)|(1u<<1)));             /* Magic worn; Rogue, Martial most used */
    assert(d.unkept[0]==((1u<<0)|(1u<<11)));                         /* logged, levels stay */
    assert(d.level[0][0]==4&&d.level[0][11]==2);
    assert(d.committed[1]==(1u<<4)&&d.committed[2]==0);
    assert(som_commit_migrate(&d)==0);                               /* once */
    /* an old save (before classless games): the classes worn now */
    som_disc_init(&d);d.selected=10;
    som_commit_migrate(&d);
    assert(d.committed[0]==(1u<<10)&&d.committed[1]==(1u<<SOM_GIRL_DEFAULT_CLASS)&&
           d.committed[2]==(1u<<SOM_SPRITE_DEFAULT_CLASS));
    assert(som_commit_free(&d,0)==2);                                /* room to commit two more */
}

static void test_menu_confirm(void){
    SomDisciplines d;classless_with_all_open(&d);
    assert(som_disc_press(&d,BTN(UP))==SOM_DISC_OPENED);
    d.cursor=som_disc_row_of(&d,1);
    /* B on an uncommitted class asks first; anything but B cancels */
    assert(som_disc_press(&d,BTN(B))==SOM_DISC_COMMIT_ASK&&d.confirm==2&&!d.confirm_release);
    assert(d.selected==SOM_DISCIPLINE_NONE&&!som_commit_count(&d,0));
    assert(som_disc_press(&d,BTN(DOWN))==SOM_DISC_COMMIT_CANCELLED&&!d.confirm&&!som_commit_count(&d,0));
    d.cursor=som_disc_row_of(&d,1);
    assert(som_disc_press(&d,BTN(B))==SOM_DISC_COMMIT_ASK);
    assert(som_disc_press(&d,BTN(B))==SOM_DISC_COMMITTED&&d.selected==1&&som_commit_has(&d,0,1));
    char line[33];som_disc_line(&d,1u+som_disc_row_of(&d,1),line);assert(line[1]=='*');
    /* committed but not worn: '+'; switching to it needs no question */
    som_commit_add(&d,0,2);som_disc_line(&d,1u+som_disc_row_of(&d,2),line);assert(line[1]=='+');
    d.cursor=som_disc_row_of(&d,2);
    assert(som_disc_press(&d,BTN(B))==SOM_DISC_SELECTED&&d.selected==2);
    /* full: refused with the reason */
    som_commit_add(&d,0,3);d.cursor=som_disc_row_of(&d,9);
    assert(som_disc_press(&d,BTN(B))==SOM_DISC_COMMIT_REFUSED&&d.refusal==SOM_COMMIT_FULL);
    /* R2 releases, asked first, never on a combat map */
    d.cursor=som_disc_row_of(&d,3);d.combat_map=1;
    assert(som_disc_press(&d,BTN(R2))==SOM_DISC_COMMIT_REFUSED&&d.refusal==SOM_COMMIT_COMBAT);
    d.combat_map=0;
    assert(som_disc_press(&d,BTN(R2))==SOM_DISC_COMMIT_ASK&&d.confirm_release);
    assert(som_disc_press(&d,BTN(B))==SOM_DISC_RELEASED&&!som_commit_has(&d,0,3)&&d.sealed[0]==1);
    d.cursor=som_disc_row_of(&d,9);
    assert(som_disc_press(&d,BTN(B))==SOM_DISC_COMMIT_REFUSED&&d.refusal==SOM_COMMIT_SEALED);
    /* the girl's own commitments (X: next member) */
    assert(som_disc_press(&d,BTN(X))==SOM_DISC_WHO&&d.who==1);
    d.cursor=som_disc_row_of(&d,9);
    assert(som_disc_press(&d,BTN(B))==SOM_DISC_COMMIT_ASK&&d.confirm_who==1);
    assert(som_disc_press(&d,BTN(B))==SOM_DISC_COMMITTED&&d.party[0]==9&&som_commit_has(&d,1,9));
    assert(!som_commit_has(&d,0,9));
    /* not in force (no save in play yet): the old free choice */
    SomDisciplines legacy;som_disc_init(&legacy);
    som_disc_press(&legacy,BTN(UP));legacy.cursor=som_disc_row_of(&legacy,5);
    assert(som_disc_press(&legacy,BTN(B))==SOM_DISC_SELECTED&&legacy.selected==5);
}

static void test_ai_compliance(void){
    /* L2+R1 and the AI's order steps only through committed classes */
    SomDisciplines d;classless_with_all_open(&d);
    som_commit_add(&d,0,2);som_commit_add(&d,0,7);som_commit_add(&d,0,12);d.selected=2;
    assert(som_disc_order_step_for(&d,0,2,1)==7);
    assert(som_disc_order_step_for(&d,0,7,1)==12);
    assert(som_disc_order_step_for(&d,0,12,1)==2);
    assert(som_disc_order_step_for(&d,0,2,-1)==12);
    /* a hero with nothing committed stays as he is */
    assert(som_disc_order_step_for(&d,1,SOM_DISCIPLINE_NONE,1)==SOM_DISCIPLINE_NONE);
    /* the field switch rule */
    assert(som_commit_switch_ok(1,1,1,0));                          /* the menu: paused */
    assert(!som_commit_switch_ok(0,1,0,~0ul));                      /* mid-attack */
    assert(!som_commit_switch_ok(0,0,1,~0ul));                      /* mid-move */
    assert(!som_commit_switch_ok(0,0,0,SOM_COMMIT_HURT_FRAMES-1u));  /* just hit */
    assert(som_commit_switch_ok(0,0,0,SOM_COMMIT_HURT_FRAMES));
}

static void test_record(void){
    SomProgress p;som_prog_fresh(&p,0x1234);som_prog_classless(&p);
    p.owner=0xABCD;p.slot=1;
    SomDisciplines d;som_disc_init(&d);
    som_prog_to_disc(&p,&d);
    assert(d.commit_set&&!d.migrated&&!som_commit_count(&d,0));   /* a new game: in force, empty */
    for(unsigned w=0;w<3u;w++)d.can[w]=0xFFFFu;
    som_commit_add(&d,0,1);som_commit_add(&d,0,10);som_commit_add(&d,2,6);
    som_commit_release(&d,0,10,0);d.selected=1;
    som_prog_from_disc(&p,&d);
    char text[SOM_PROG_TEXT_MAX];
    const size_t n=som_prog_format(&p,text,sizeof(text));
    assert(n&&strstr(text,"commit1 0002 0000 0040 1 0 0 1 0 0\n"));
    SomProgress q;assert(som_prog_parse(text,n,&q)==SOM_PROG_OK);
    assert(q.commit_set&&q.committed[0]==2&&q.committed[2]==0x40&&q.sealed[0]==1&&q.respecs[0]==1);
    SomDisciplines back;som_disc_init(&back);som_prog_to_disc(&q,&back);
    assert(back.commit_set&&!back.migrated&&back.committed[0]==2&&back.sealed[0]==1&&
           back.held[0]&2u&&back.committed[2]==0x40);
    /* the save-state trailer carries the same text */
    uint8_t trailer[SOM_PROG_TRAILER_SIZE];
    assert(som_prog_trailer_write(&p,trailer)==SOM_PROG_TRAILER_SIZE);
    SomProgress t;assert(som_prog_trailer_read(trailer,&t)==SOM_PROG_OK&&t.committed[2]==0x40);
    /* an older record (no commit1 line) loads and migrates */
    SomProgress old;som_prog_fresh(&old,1);old.owner=7;old.selected=11;old.level[0][11]=6;
    old.commit_set=0;
    const size_t m=som_prog_format(&old,text,sizeof(text));
    assert(m&&!strstr(text,"commit1"));
    assert(som_prog_parse(text,m,&q)==SOM_PROG_OK&&!q.commit_set);
    som_disc_init(&back);som_prog_to_disc(&q,&back);
    assert(back.commit_set&&back.migrated&&back.committed[0]==(1u<<11));
    /* a damaged commit line: the record is refused, never half-read */
    char bad[SOM_PROG_TEXT_MAX];
    {   const char *body="som-progress 2\nsave 0000000000000007\nslot 0\nrom 0000000000000001\nselected 255\n";
        size_t k=(size_t)snprintf(bad,sizeof(bad),"%s",body);
        for(unsigned i=0;i<SOM_DISCIPLINE_COUNT;i++)k+=(size_t)snprintf(bad+k,sizeof(bad)-k,"d %u 1 0\n",i);
        k+=(size_t)snprintf(bad+k,sizeof(bad)-k,"commit1 ffff 0 0 0 0 0 0 0 0\n");   /* 16 classes > 3 */
        const uint64_t sum=som_prog_hash((const uint8_t*)bad,k);
        k+=(size_t)snprintf(bad+k,sizeof(bad)-k,"sum %016llx\n",(unsigned long long)sum);
        assert(som_prog_parse(bad,k,&q)==SOM_PROG_CORRUPT);
    }
}

static void test_ledger(void){
    SomXpLedger l;som_xpl_clear(&l);
    /* an invulnerable target: the queue landed, no HP lost -> withheld */
    assert(som_xpl_add(&l,0,10,1,0,7,5,40,0,1,100,"weapon hit")==SOM_XPL_ADDED);
    SomXpPending *e=&l.p[0];
    assert(som_xpl_judge(e,5,40,0,120)==SOM_XPL_WAIT);
    assert(som_xpl_judge(e,5,40,0,100+SOM_XPL_WINDOW)==SOM_XPL_WITHHELD);
    /* a real hit: HP lower than before the blow */
    assert(som_xpl_judge(e,5,31,0,101)==SOM_XPL_CONFIRMED);
    /* a kill: the slot emptied, but that occupant was defeated */
    assert(som_xpl_judge(e,6,0,1,101)==SOM_XPL_CONFIRMED);
    /* gone without a defeat (another occupant, a map change) */
    assert(som_xpl_judge(e,6,40,0,101)==SOM_XPL_WITHHELD);
    /* the same blow twice is one entry */
    assert(som_xpl_add(&l,0,10,1,0,7,5,40,0,1,100,"weapon hit")==SOM_XPL_DUPLICATE);
    assert(som_xpl_add(&l,0,10,1,0,7,5,39,0,1,101,"weapon hit")==SOM_XPL_ADDED);
    /* own side (familiar, raised undead, mind control, the clones' slot) */
    assert(som_xpl_add(&l,6,4,6,1,7,9,40,1,0,100,"familiar")==SOM_XPL_OWN_SIDE&&l.refused==1);
    assert(som_xpl_add(&l,16,4,6,1,7,9,40,0,0,100,"x")==SOM_XPL_BAD);
    assert(som_xpl_add(&l,0,4,6,3,7,9,40,0,0,100,"x")==SOM_XPL_BAD);
    for(unsigned i=0;i<SOM_XPL_CAP;i++)som_xpl_add(&l,1,4,2,i%3u,7,i,40,0,0,200+i,"fill");
    assert(l.full>0);
    /* event ids are distinct per blow and never collide with frame ids */
    SomXpPending a={1,0,1,0,7,0,0,10,40,5,100,"a"},b=a;b.slot=1;
    assert(som_xpl_event(&a)!=som_xpl_event(&b)&&som_xpl_event(&a)!=som_xp_event(100,1));
    /* evasions: once per monster occupant per SOM_XP_REPEAT_FRAMES */
    SomXpRepeat r;memset(&r,0,sizeof(r));
    assert(som_xp_repeat_ok(&r,3,0,5,1000));
    assert(!som_xp_repeat_ok(&r,3,0,5,1000+SOM_XP_REPEAT_FRAMES-1u));
    assert(som_xp_repeat_ok(&r,3,1,5,1001));                        /* another monster */
    assert(som_xp_repeat_ok(&r,3,0,6,1002));                        /* a new occupant */
    assert(som_xp_repeat_ok(&r,3,0,5,1000+SOM_XP_REPEAT_FRAMES));
    /* healing: nothing for a full (or fallen) target, else what it gave */
    assert(som_xp_heal_gain(50,50,20)==0&&som_xp_heal_gain(0,50,20)==0);
    assert(som_xp_heal_gain(45,50,20)==5&&som_xp_heal_gain(10,50,20)==20);
}

/* A save state taken before a fight and loaded after it brings the XP back
 * to the snapshot: replaying the fight ends where one play ended, never at
 * twice the XP. */
static void test_state_replay(void){
    SomDisciplines d;som_disc_init(&d);som_commit_fresh(&d);
    SomProgress p;som_prog_fresh(&p,1);p.owner=9;
    som_prog_from_disc(&p,&d);
    uint8_t state[SOM_PROG_TRAILER_SIZE];
    assert(som_prog_trailer_write(&p,state));
    for(unsigned long f=1;f<=4;f++)assert(som_disc_award(&d,0,0,10,som_xp_event(f,1),1));
    const uint32_t one_play=d.experience[0][0];
    SomProgress back;assert(som_prog_trailer_read(state,&back)==SOM_PROG_OK);
    som_prog_to_disc(&back,&d);
    assert(d.experience[0][0]==0);
    for(unsigned long f=1;f<=4;f++)assert(som_disc_award(&d,0,0,10,som_xp_event(f,1),1));
    assert(d.experience[0][0]==one_play);
    /* the per-species fading is not in the state: a replay fades further */
    SomXpDecay decay;memset(&decay,0,sizeof(decay));
    unsigned first=0,replay=0;
    for(unsigned long f=1;f<=4;f++)first+=som_xp_scaled(&decay,7,10,f);
    for(unsigned long f=5;f<=8;f++)replay+=som_xp_scaled(&decay,7,10,f);
    assert(replay<first);
}

/* Directive 5 (2026-12-22): every hero keeps their own class levels. */
static void test_per_hero(void){
    SomDisciplines d;som_disc_init(&d);
    /* the girl's blows pay the girl, not the boy or the sprite */
    for(unsigned long f=1;f<=10;f++)assert(som_disc_award(&d,1,3,10,som_xp_event(f,1),1));
    assert(d.level[1][3]==2&&d.level[0][3]==1&&d.level[2][3]==1);
    /* one event pays each hero at most once, but two heroes may share it */
    assert(som_disc_award(&d,0,3,10,som_xp_event(99,1),1)&&!som_disc_award(&d,0,3,10,som_xp_event(99,1),1));
    assert(som_disc_award(&d,2,3,10,som_xp_event(99,1),1));
    assert(!som_disc_award(&d,3,3,10,som_xp_event(100,1),1));             /* no fourth hero */
    assert(som_disc_level(&d,1,3)==2&&som_disc_level(&d,7,3)==1);
    /* record round trip keeps the three apart */
    SomProgress p;som_prog_fresh(&p,1);p.owner=5;som_prog_from_disc(&p,&d);
    p.level[2][9]=40;p.experience[2][9]=1234;p.level[0][0]=100;p.experience[0][0]=0;
    char text[SOM_PROG_TEXT_MAX];size_t n=som_prog_format(&p,text,sizeof(text));
    assert(n&&strstr(text,"dh1 0 ")&&strstr(text,"dh1 2 "));
    SomProgress q;assert(som_prog_parse(text,n,&q)==SOM_PROG_OK&&q.per_hero);
    assert(!memcmp(q.level,p.level,sizeof(p.level))&&!memcmp(q.experience,p.experience,sizeof(p.experience)));
    /* an older core reads only the d lines: each class's best hero */
    assert(strstr(text,"d 9 40 1234\n")&&strstr(text,"d 3 2 0\n")&&strstr(text,"d 0 100 0\n"));
    /* a record from before (d lines only) gives every hero the party's levels */
    char old[SOM_PROG_TEXT_MAX];size_t m=0;
    for(const char *line=text;*line;){
        const char *end=strchr(line,'\n');const size_t len=(size_t)(end-line)+1u;
        if(strncmp(line,"dh1 ",4)&&strncmp(line,"sum ",4)){memcpy(old+m,line,len);m+=len;}
        line=end+1;
    }
    m+=(size_t)snprintf(old+m,sizeof(old)-m,"sum %016llx\n",(unsigned long long)som_prog_hash((const uint8_t*)old,m));
    SomProgress mig;assert(som_prog_parse(old,m,&mig)==SOM_PROG_OK&&!mig.per_hero);
    for(unsigned h=0;h<3u;h++)assert(mig.level[h][9]==40&&mig.experience[h][9]==1234&&mig.level[h][3]==2&&mig.level[h][0]==100);
    /* a damaged per-hero line is refused, never half-applied */
    char bad[SOM_PROG_TEXT_MAX];memcpy(bad,text,n);
    char *dh=strstr(bad,"dh1 1 ");dh[6]='z';
    assert(som_prog_parse(bad,n,&q)==SOM_PROG_CORRUPT);
    /* the worst record still fits the save-state trailer */
    SomProgress w;som_prog_fresh(&w,~0ull);w.owner=~0ull;w.slot=3;w.selected=15;
    for(unsigned h=0;h<3u;h++)for(unsigned i=0;i<SOM_DISCIPLINE_COUNT;i++){w.level[h][i]=99;w.experience[h][i]=2574;}
    w.classless=1;w.party[0]=w.party[1]=15;w.held[0]=w.held[1]=w.held[2]=0xFFFF;
    w.perks[0]=w.perks[1]=w.perks[2]=w.perks[3]=0xFFFFFFFFu;
    w.loadout_set=1;
    for(unsigned h=0;h<3u;h++){w.loadout_n[h]=SOM_PROG_LOADOUT_MAX;for(unsigned i=0;i<SOM_PROG_LOADOUT_MAX;i++)w.loadout[h][i]=(uint16_t)(60000u+i);}
    w.look_set=1;for(unsigned h=0;h<3u;h++){w.look[h][0]=7;w.look[h][1]=255;w.look[h][2]=15;}
    w.commit_set=1;for(unsigned h=0;h<3u;h++){w.committed[h]=0x7;w.sealed[h]=3;w.respecs[h]=65535;}
    w.banter_set=1;w.banter_profile[0]=3;w.banter_profile[1]=1;for(unsigned i=2;i<14;i++)w.banter_profile[i]=100;
    n=som_prog_format(&w,text,sizeof(text));
    printf("worst-case record: %zu of %u bytes\n",n,SOM_PROG_TEXT_MAX);
    assert(n&&som_prog_parse(text,n,&q)==SOM_PROG_OK&&!memcmp(q.level,w.level,sizeof(w.level)));
    uint8_t trailer[SOM_PROG_TRAILER_SIZE];
    assert(som_prog_trailer_write(&w,trailer)==SOM_PROG_TRAILER_SIZE&&som_prog_trailer_read(trailer,&q)==SOM_PROG_OK);
}

int main(void){
    test_commit_rules();
    test_respec();
    test_migration();
    test_menu_confirm();
    test_ai_compliance();
    test_record();
    test_ledger();
    test_state_replay();
    test_per_hero();
    puts("PASS: progression (commitments, migration, respec, menu, AI order, record, XP ledger, state replay, per hero)");
    return 0;
}
