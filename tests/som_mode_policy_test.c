/* Mode policy (roadmap A6): the table, entry conditions, the lifecycle,
 * inventory scopes, defeat, the save-state record and loads. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_mode_policy.h"
#include "../src/som_mapgen.h"

static uint8_t ram[0x20000];

static void put16(unsigned a,unsigned v){ram[a]=(uint8_t)v;ram[a+1]=(uint8_t)(v>>8);}
static void member(unsigned who,unsigned hp,unsigned max,unsigned mp,unsigned mpmax,unsigned x,unsigned y){
    const unsigned o=0xE000u+0x200u*who;
    ram[o]=1;put16(o+0x182,hp);put16(o+0x184,max);ram[o+0x186]=(uint8_t)mp;ram[o+0x187]=(uint8_t)mpmax;
    put16(o+2,x);put16(o+4,y);
}
static void field(unsigned map){
    memset(ram,0,sizeof(ram));
    put16(0xDC,map);put16(0x108,0x1234);
    member(0,120,200,10,30,100,200);member(1,80,150,40,40,110,210);
    memset(ram+SOM_MODE_RING,0xFF,SOM_MODE_RING_SLOTS);
    ram[SOM_MODE_RING+0]=(uint8_t)(0x40|0);    /* 2 Candies */
    ram[SOM_MODE_RING+1]=(uint8_t)(0x20|4);    /* 1 Medical Herb */
}
static unsigned count(unsigned id){
    for(unsigned i=0;i<SOM_MODE_RING_SLOTS;i++)
        if(ram[SOM_MODE_RING+i]!=0xFF&&(ram[SOM_MODE_RING+i]&15u)==id)return (ram[SOM_MODE_RING+i]>>4)/2u;
    return 0;
}
static const SomModeEntry ok_entry={1,1,10,1,8,4};

static void table(void){
    /* the region's constants agree with the generator */
    assert(SOM_MODE_REGION_MAP==SOMG_MAP&&SOM_MODE_REGION_SLOTS==SOMG_SLOTS);
    for(unsigned m=0;m<SOM_MODE_COUNT;m++){
        const SomModePolicy *p=som_mode_policy(m);
        assert(p->name&&*p->name);
        assert(p->map_first<=p->map_last);
        assert(p->load_with<=SOM_LOAD_ABANDON&&p->load_without<=SOM_LOAD_ABANDON);
        if(m)assert(p->enter_needs&SOM_ENTER_FIELD_IDLE);     /* every mode starts from field control */
        if(p->map_first)assert(p->home_transition<0x400u);    /* a mode with maps has a way home */
    }
    assert(!strcmp(som_mode_name(SOM_MODE_ARENA),"arena")&&!strcmp(som_mode_name(99),"campaign"));
    /* C2: defeat in the region sends the party home, trip items lost */
    const SomModePolicy *r=som_mode_policy(SOM_MODE_REGION);
    assert(r->defeat==SOM_DEFEAT_SEND_HOME&&r->inventory==SOM_INV_TEMPORARY&&r->home_transition==148u);
    assert(som_mode_policy(SOM_MODE_ARENA)->defeat==SOM_DEFEAT_CARRY_OUT);
    assert(som_mode_policy(SOM_MODE_MANAPLAY)->load_with==SOM_LOAD_ABANDON);
    /* the intrigues are in save states: with the record they go on, without it the party is sent home */
    const SomModePolicy *in=som_mode_policy(SOM_MODE_INTRIGUE);
    assert(!strcmp(in->name,"intrigue")&&in->map_first==503u&&in->load_with==SOM_LOAD_RESUME&&in->load_without==SOM_LOAD_ABANDON&&in->save_states);
}
static void entry(void){
    SomModeState s;som_mode_reset(&s);
    SomModeEntry e=ok_entry;
    assert(som_mode_can_enter(&s,SOM_MODE_REGION,&e)==SOM_MODE_OK);
    assert(som_mode_can_enter(&s,SOM_MODE_NONE,&e)==SOM_MODE_REFUSE_MODE);
    e.party_level=3;assert(som_mode_can_enter(&s,SOM_MODE_REGION,&e)==SOM_MODE_REFUSE_LEVEL);
    assert(som_mode_can_enter(&s,SOM_MODE_ARENA,&e)==SOM_MODE_OK);          /* the arena has no level */
    e=ok_entry;e.keeper_open=0;assert(som_mode_can_enter(&s,SOM_MODE_REGION,&e)==SOM_MODE_REFUSE_KEEPER);
    e=ok_entry;e.from_source=0;assert(som_mode_can_enter(&s,SOM_MODE_REGION,&e)==SOM_MODE_REFUSE_SOURCE);
    e=ok_entry;e.field_idle=0;assert(som_mode_can_enter(&s,SOM_MODE_ARENA,&e)==SOM_MODE_REFUSE_NOT_IDLE);
    e=ok_entry;e.people=2;assert(som_mode_can_enter(&s,SOM_MODE_MANAPLAY,&e)==SOM_MODE_REFUSE_PEOPLE);
    field(52);som_mode_begin(&s,SOM_MODE_ARENA,ram,0x1E7,NULL,10);
    assert(som_mode_can_enter(&s,SOM_MODE_REGION,&ok_entry)==SOM_MODE_REFUSE_BUSY);  /* one mode at a time */
}
static void arena_cycle(void){
    SomModeState s;som_mode_reset(&s);
    field(52);
    som_mode_begin(&s,SOM_MODE_ARENA,ram,0x1E7,NULL,100);
    assert(s.phase==SOM_MODE_ENTERING&&s.entries==1&&s.snap.origin_map==52&&s.snap.back==0x1E7&&s.snap.rope==0x1234);
    assert(s.snap.member[0].present&&s.snap.member[0].hp==120&&s.snap.member[0].x==100&&!s.snap.member[2].present);
    assert(som_mode_tick(&s,52,200)==SOM_MODE_EV_NONE);                       /* the fade */
    assert(som_mode_tick(&s,SOM_ARENA_MAP,240)==SOM_MODE_EV_ARRIVED&&s.phase==SOM_MODE_ACTIVE);
    assert(som_mode_tick(&s,SOM_ARENA_MAP,300)==SOM_MODE_EV_NONE);
    /* out by the gate: back the way it came, nothing restored */
    unsigned act=som_mode_end(&s,SOM_MODE_END_NORMAL,400);
    assert(act&SOM_ACT_GO_BACK);assert(!(act&(SOM_ACT_RING_DROP_GAINS|SOM_ACT_RING_RESTORE|SOM_ACT_STAND_UP)));
    assert(s.phase==SOM_MODE_EXITING&&som_mode_way_out(&s)==0x1E7);
    assert(som_mode_end(&s,SOM_MODE_END_DEFEAT,401)==0);                       /* already ending */
    assert(som_mode_tick(&s,SOM_ARENA_MAP,410)==SOM_MODE_EV_NONE);
    assert(som_mode_tick(&s,52,480)==SOM_MODE_EV_FINISHED&&s.phase==SOM_MODE_IDLE&&s.ended==SOM_MODE_END_NORMAL);
    /* again: a second entry, a defeat this time */
    field(52);
    som_mode_begin(&s,SOM_MODE_ARENA,ram,SOM_MODE_NO_TRANSITION,NULL,500);
    assert(s.entries==2&&som_mode_way_out(&s)==SOM_ARENA_HOME);               /* the way back lost: Watts' forge */
    som_mode_tick(&s,SOM_ARENA_MAP,520);
    ram[SOM_MODE_RING+0]=(uint8_t)(0x20|0);                                  /* a Candy eaten */
    put16(0xE182,0);put16(0xE382,0);
    act=som_mode_end(&s,SOM_MODE_END_DEFEAT,600);
    assert((act&SOM_ACT_GO_BACK)&&(act&SOM_ACT_STAND_UP)&&(act&SOM_ACT_CLEAN)&&!(act&SOM_ACT_VITALS_ENTRY));
    assert(som_mode_apply(&s,act,ram)==0);
    assert(ram[0xE182]==1&&ram[0xE382]==1&&count(0)==1);                     /* stood up; items kept as used */
    /* never arrived: failed after the policy's frames, nothing to do */
    som_mode_reset(&s);field(52);
    som_mode_begin(&s,SOM_MODE_ARENA,ram,0x1E7,NULL,1000);
    assert(som_mode_tick(&s,52,1000+600)==SOM_MODE_EV_NONE);
    assert(som_mode_tick(&s,52,1000+601)==SOM_MODE_EV_FAILED&&s.phase==SOM_MODE_IDLE&&s.ended==SOM_MODE_END_FAILED);
}
static void region_cycle(void){
    SomModeState s;som_mode_reset(&s);
    field(137);
    som_mode_begin(&s,SOM_MODE_REGION,ram,SOM_MODE_NO_TRANSITION,NULL,0);
    assert(som_mode_tick(&s,500,140)==SOM_MODE_EV_ARRIVED);
    assert(som_mode_tick(&s,501,700)==SOM_MODE_EV_NONE&&som_mode_tick(&s,502,1400)==SOM_MODE_EV_NONE);
    /* a chest: two Walnuts and one more Herb; walked out: kept */
    ram[SOM_MODE_RING+2]=(uint8_t)(0x40|3);ram[SOM_MODE_RING+1]=(uint8_t)(0x40|4);
    assert(som_mode_tick(&s,137,2000)==SOM_MODE_EV_LEFT&&s.phase==SOM_MODE_IDLE&&s.ended==SOM_MODE_END_NORMAL);
    assert(count(3)==2&&count(4)==2);
    /* the next trip: Candy used, Walnut and a Herb found, then beaten */
    som_mode_begin(&s,SOM_MODE_REGION,ram,SOM_MODE_NO_TRANSITION,NULL,3000);
    som_mode_tick(&s,500,3100);
    ram[SOM_MODE_RING+0]=(uint8_t)(0x20|0);                                  /* Candy 2 -> 1 */
    ram[SOM_MODE_RING+2]=(uint8_t)(0x60|3);                                  /* Walnut 2 -> 3 */
    ram[SOM_MODE_RING+3]=(uint8_t)(0x20|1);                                  /* a Chocolate, new */
    put16(0xE182,0);put16(0xE382,0);ram[0xE186]=0;
    const unsigned act=som_mode_end(&s,SOM_MODE_END_DEFEAT,3200);
    assert((act&SOM_ACT_GO_HOME)&&(act&SOM_ACT_RING_DROP_GAINS)&&(act&SOM_ACT_VITALS_ENTRY));
    assert(som_mode_way_out(&s)==148u);                                          /* no way back: home */
    assert(som_mode_policy(s.mode)->home_transition==148u);
    assert(som_mode_apply(&s,act,ram)==2);                                   /* the Walnut and the Chocolate */
    assert(count(0)==1&&count(1)==0&&count(3)==2&&count(4)==2);
    assert(ram[SOM_MODE_RING+3]==0xFF);                                       /* closed up */
    assert(som_mode_u16(ram+0xE182)==120&&som_mode_u16(ram+0xE382)==80&&ram[0xE186]==10);  /* as at entry */
    assert(s.phase==SOM_MODE_EXITING);
    assert(som_mode_tick(&s,501,3250)==SOM_MODE_EV_NONE);
    assert(som_mode_tick(&s,137,3300)==SOM_MODE_EV_FINISHED&&s.ended==SOM_MODE_END_DEFEAT);
}
static void ring(void){
    uint8_t entry[SOM_MODE_RING_SLOTS],now[SOM_MODE_RING_SLOTS];
    memset(entry,0xFF,sizeof(entry));memset(now,0xFF,sizeof(now));
    entry[0]=0x40|2;entry[1]=0x20|5;                 /* 2 Royal Jam, 1 of id 5 */
    now[0]=0x20|7;now[1]=0x80|2;now[2]=0x20|5;now[3]=0x30|9;  /* new id 7, 4 Jam, id 5, odd code */
    assert(som_mode_ring_drop_gains(now,entry)==3);
    assert(now[0]==(0x40|2)&&now[1]==(0x20|5)&&now[2]==(0x30|9)&&now[3]==0xFF);
    /* the ring restored whole */
    SomModeState s;som_mode_reset(&s);field(52);
    som_mode_begin(&s,SOM_MODE_ARENA,ram,1,NULL,0);
    memset(ram+SOM_MODE_RING,0xFF,SOM_MODE_RING_SLOTS);
    som_mode_apply(&s,SOM_ACT_RING_RESTORE,ram);
    assert(count(0)==2&&count(4)==1);
}
static void manaplay(void){
    SomModeState s;som_mode_reset(&s);field(257);
    som_mode_begin(&s,SOM_MODE_MANAPLAY,ram,SOM_MODE_NO_TRANSITION,NULL,5);
    assert(s.phase==SOM_MODE_ACTIVE&&s.map==257);                             /* in place: at once */
    assert(som_mode_tick(&s,257,100)==SOM_MODE_EV_NONE);
    assert(som_mode_tick(&s,258,200)==SOM_MODE_EV_LEFT&&s.ended==SOM_MODE_END_ABANDON);
    som_mode_begin(&s,SOM_MODE_MANAPLAY,ram,SOM_MODE_NO_TRANSITION,NULL,300);
    const unsigned act=som_mode_end(&s,SOM_MODE_END_NORMAL,400);              /* the game is over */
    assert(act==SOM_ACT_CLEAN&&s.phase==SOM_MODE_IDLE);
}
static void records(void){
    SomModeState s,t;som_mode_reset(&s);field(52);
    uint8_t ai[SOM_MODE_AI_BYTES];for(unsigned i=0;i<sizeof(ai);i++)ai[i]=(uint8_t)(i*7);
    som_mode_begin(&s,SOM_MODE_ARENA,ram,0x1E7,ai,77);
    som_mode_tick(&s,SOM_ARENA_MAP,90);
    s.extra[0]=SOM_ARENA_WAVES;s.extra[1]=4;
    uint8_t rec[SOM_MODE_STATE_SIZE];
    som_mode_pack(&s,rec);
    assert(som_mode_record_is(rec)&&som_mode_unpack(&t,rec));
    assert(t.mode==SOM_MODE_ARENA&&t.phase==SOM_MODE_ACTIVE&&t.extra[1]==4&&t.snap.back==0x1E7&&t.snap.rope==0x1234);
    assert(t.snap.member[1].hp==80&&t.snap.member[1].mp==40&&t.snap.member[1].y==210&&!memcmp(t.snap.ai,ai,sizeof(ai)));
    assert(!memcmp(t.snap.ring,s.snap.ring,SOM_MODE_RING_SLOTS)&&t.entries==1);
    rec[30]^=1;assert(!som_mode_record_is(rec));                              /* checksum */
    rec[30]^=1;rec[8]=2;assert(!som_mode_record_is(rec));                     /* another layout */
    uint8_t junk[SOM_MODE_STATE_SIZE];memset(junk,0x5A,sizeof(junk));assert(!som_mode_record_is(junk));
}
static void loads(void){
    SomModeState s,saved;unsigned was=0;
    uint8_t rec[SOM_MODE_STATE_SIZE],idle[SOM_MODE_STATE_SIZE];
    /* a state saved inside the arena, loaded after the party left: resumed */
    field(52);som_mode_reset(&saved);
    som_mode_begin(&saved,SOM_MODE_ARENA,ram,0x1E7,NULL,10);som_mode_tick(&saved,SOM_ARENA_MAP,50);
    som_mode_pack(&saved,rec);
    som_mode_reset(&s);som_mode_pack(&s,idle);
    s.entries=5;
    assert(som_mode_on_load(&s,rec,SOM_MODE_ARENA,ram,900,&was)==SOM_LOAD_RESUME&&was==SOM_MODE_NONE);
    assert(som_mode_is(&s,SOM_MODE_ARENA)&&s.phase==SOM_MODE_ACTIVE&&s.snap.back==0x1E7&&s.since==900&&s.entries==5);
    /* and again (repeated loads change nothing) */
    assert(som_mode_on_load(&s,rec,SOM_MODE_ARENA,ram,950,&was)==SOM_LOAD_RESUME&&was==SOM_MODE_ARENA);
    assert(som_mode_is(&s,SOM_MODE_ARENA)&&s.entries==5);
    /* a state from outside every mode: idle */
    assert(som_mode_on_load(&s,idle,SOM_MODE_NONE,ram,1000,&was)==SOM_LOAD_RESUME&&was==SOM_MODE_ARENA&&!som_mode_busy(&s));
    /* inside the arena, no record (an older state): adopted, the way back unknown */
    field(SOM_ARENA_MAP);
    assert(som_mode_on_load(&s,NULL,SOM_MODE_ARENA,ram,1100,&was)==SOM_LOAD_ADOPT);
    assert(som_mode_is(&s,SOM_MODE_ARENA)&&s.phase==SOM_MODE_ACTIVE&&som_mode_way_out(&s)==SOM_ARENA_HOME);
    /* a record for another mode than the one the RAM stands in: adopt that one */
    assert(som_mode_on_load(&s,rec,SOM_MODE_REGION,ram,1200,&was)==SOM_LOAD_ADOPT&&som_mode_is(&s,SOM_MODE_REGION));
    assert(som_mode_way_out(&s)==148u);
    /* ManaPlay is not in states: a load ends it, with or without a record */
    field(257);som_mode_reset(&s);
    som_mode_begin(&s,SOM_MODE_MANAPLAY,ram,SOM_MODE_NO_TRANSITION,NULL,5);
    som_mode_pack(&s,rec);
    assert(som_mode_on_load(&s,NULL,SOM_MODE_NONE,ram,10,&was)==SOM_LOAD_ABANDON&&was==SOM_MODE_MANAPLAY&&!som_mode_busy(&s));
    som_mode_begin(&s,SOM_MODE_MANAPLAY,ram,SOM_MODE_NO_TRANSITION,NULL,5);
    assert(som_mode_on_load(&s,rec,SOM_MODE_NONE,ram,10,&was)==SOM_LOAD_ABANDON&&!som_mode_busy(&s));
    assert(som_mode_on_load(&s,idle,SOM_MODE_NONE,ram,10,&was)==SOM_LOAD_RESUME&&!som_mode_busy(&s));
}
int main(void){
    (void)som_mode_phase_names;(void)som_mode_end_names;(void)som_mode_refusal_names;
    (void)somg_ascii;(void)somg_slot_holds;   /* som_mapgen.h only for its constants */
    table();entry();arena_cycle();region_cycle();ring();manaplay();records();loads();
    puts("som_mode_policy_test: ok");
    return 0;
}
