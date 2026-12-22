#include <assert.h>
#include <stdio.h>
#include "../src/vendor/libretro.h"
#include "../src/som_overlay.h"
#include "../src/som_manaplay_invite.h"
#include "../src/som_shadow_town_ui.h"
#include "../src/som_mode_policy.h"

static uint8_t ram[0x20000], original[sizeof(ram)];
static SwTown v;
static unsigned draws;
static void capture(const void *p,unsigned width,unsigned height,size_t pitch){
    assert(p&&width==256&&height==224&&(pitch==512||pitch==1024));draws++;
}
static void actor(unsigned slot,unsigned kind,unsigned x,unsigned y){
    uint8_t *o=ram+0xE000u+slot*0x200u;o[0]=1;o[0x3D]=(uint8_t)kind;
    o[2]=(uint8_t)x;o[3]=(uint8_t)(x>>8);o[4]=(uint8_t)y;o[5]=(uint8_t)(y>>8);
}
static void fixture(void){
    memset(ram,0,sizeof(ram));ram[0xDC]=1;ram[0xDD]=1;ram[0xE4]=1;ram[0xE6]=15;
    actor(0,0,180,180);actor(1,1,180,180);actor(2,2,180,180);
    for(unsigned i=3;i<8;i++)actor(i,i==5?MP_NEKO_KIND:0xA0u+i,180,180);
    actor(15,0xAA,400,400);actor(8,0x10,200,200); /* monster-looking object excluded */
    memcpy(original,ram,sizeof(ram));
}
static void press(SwTown *w,uint16_t pad){swt_tick(w,0);swt_tick(w,pad);}
static void adjacent(SwTown *w,unsigned seat){
    static const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
    for(unsigned i=0;i<4;i++){
        int x=w->pos[seat].x+dx[i],y=w->pos[seat].y+dy[i];
        if(!sa_city_walkable(&w->city,x,y))continue;
        SaPoint p={(uint8_t)x,(uint8_t)y};
        if(swt_occupied(w,p,w->game.s.n,0))continue;
        w->pos[0]=p;if(swt_near(w)==seat)return;
    }
}
static void check_connected(const SwTown *w){
    SaPoint queue[SA_W*SA_H];uint8_t seen[SA_H][SA_W]={0};unsigned head=0,tail=0;
    queue[tail++]=w->pos[0];seen[w->pos[0].y][w->pos[0].x]=1;
    static const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
    while(head<tail){SaPoint p=queue[head++];for(unsigned d=0;d<4;d++){
        int x=p.x+dx[d],y=p.y+dy[d];if(!sa_city_walkable(&w->city,x,y)||seen[y][x])continue;
        seen[y][x]=1;queue[tail++]=(SaPoint){(uint8_t)x,(uint8_t)y};
    }}
    for(unsigned i=0;i<w->game.s.n;i++)assert(seen[w->pos[i].y][w->pos[i].x]);
}
/* The answer table after a menu (5B): `n` two-byte commands, cancel first.
 * A text opcode (50 and up) there leaves the event VM waiting for ever with
 * the pads frozen (Leave, 2026-12-22). WAIT markers and GOTOs only. */
static void check_answers(const uint8_t *b,unsigned len,unsigned n){
    unsigned at=0;while(at<len&&b[at]!=0x5Bu)at++;
    assert(at+1u+2u*n<=len);
    for(unsigned i=0;i<n;i++){
        const uint8_t op=b[at+1u+2u*i];
        assert(op==0x28u||(op>=0x10u&&op<=0x17u));
    }
    assert(b[at+1u]==0x10u&&b[at+2u]==MP_CLOSE_EVENT);           /* cancel closes */
}
static void check_invites(void){
    MpInvite i;assert(mp_invite_build(&i,MP_HOST_NEKO,"Neko",0x175));
    assert(i.len<=MP_INVITE_CAP&&i.yes_at&&!i.rivalry_at);
    assert(i.bytes[i.yes_at-MP_INVITE_SCRIPT-2u]==0x28u&&i.bytes[i.yes_at-MP_INVITE_SCRIPT-1u]==8u);
    check_answers(i.bytes,i.len,4u);
    /* Leave is the entry right after the Shadows marker, so the address alone
     * does not mean Shadows: only the timed wait (state 82) does. */
    ram[0xD0]=1;ram[0xD3]=0x7E;
    ram[0xD1]=(uint8_t)i.yes_at;ram[0xD2]=(uint8_t)(i.yes_at>>8);assert(mp_invite_choice(ram,&i)==0);
    ram[0xD0]=0x82;
    ram[0xD1]=(uint8_t)i.yes_at;ram[0xD2]=(uint8_t)(i.yes_at>>8);assert(mp_invite_choice(ram,&i)==1);
    /* Missing the Shadows wait marker must not select Rivalry. */
    const uint16_t after=(uint16_t)(i.yes_at+2u);
    ram[0xD1]=(uint8_t)after;ram[0xD2]=(uint8_t)(after>>8);assert(mp_invite_choice(ram,&i)==0);
    ram[0xD0]=0;assert(!mp_invite_choice(ram,&i));
    assert(mp_invite_build(&i,MP_HOST_VILLAGER,"Mira",0xFFFFu)&&i.yes_at&&!i.rivalry_at);
    check_answers(i.bytes,i.len,3u);
    const char *const labels[4]={"One","Two","Three","Four"};
    for(unsigned n=1;n<=4u;n++){
        MpMenuScript m;assert(mp_menu_build(&m,"What now?",labels,n));
        check_answers(m.v.bytes,m.v.len,n+1u);
        ram[0xD1]=(uint8_t)m.stop[0];ram[0xD2]=(uint8_t)(m.stop[0]>>8);
        ram[0xD0]=1;assert(mp_menu_answer(ram,&m)==-1);
        ram[0xD0]=0x82;assert(mp_menu_answer(ram,&m)==0);
    }
    ram[0xD0]=0;
}
int main(void){
    fixture();check_invites();fixture();
    for(unsigned seed=1;seed<=64;seed++){
        assert(swt_begin(&v,ram,1,"Neko",5,seed));
        assert(v.game.s.n==9&&v.city.town_count==6&&v.city.city_map==257);
        assert(v.game.seat_obj[0]==(MPW_HERO|1u));
        assert(v.game.seat_obj[8]==15&&v.game.s.seat[5].kind==MP_SEAT_VILLAGER);
        assert(!strcmp(v.game.s.seat[5].name,"Neko"));
        for(unsigned i=0;i<v.game.s.n;i++){
            assert(sa_city_walkable(&v.city,v.pos[i].x,v.pos[i].y));
            for(unsigned j=0;j<i;j++)assert(sa_dist(v.pos[i],v.pos[j]));
        }
        check_connected(&v);
        assert(!memcmp(original,ram,sizeof(ram)));
    }
    assert(swt_begin(&v,ram,0,"Neko",5,734));
    /* Dense town populations must never block the human's movement. */
    for(unsigned i=1;i<v.game.s.n;i++)if(sa_dist(v.pos[0],v.pos[i])==1){
        SaPoint p=v.pos[i];assert(swt_move(&v,0,(int)p.x-v.pos[0].x,(int)p.y-v.pos[0].y));break;
    }
    swt_draw(&v,0,capture);swt_draw(&v,1,capture);
    unsigned notes=v.game.nnote;
    press(&v,SWT_A);assert(v.game.nnote==notes-1u);
    while(v.game.nnote)press(&v,SWT_A);
    press(&v,SWT_Y);assert(v.panel==SWT_JOURNAL&&!v.journal.truth);
    uint32_t clock=v.game.now;press(&v,SWT_Y);assert(!v.journal.truth&&v.game.now==clock);
    swt_draw(&v,2,capture);press(&v,SWT_B);assert(v.panel==SWT_FIELD);
    assert(v.active);press(&v,SWT_START);assert(v.panel==SWT_PAUSE);clock=v.game.now;
    swt_tick(&v,0);assert(v.game.now==clock);press(&v,SWT_START);assert(v.panel==SWT_FIELD);
    unsigned actions=0;
    for(unsigned tick=0;tick<250000u&&!v.game.over;tick++){
        if(v.game.nnote){swt_ack(&v);continue;}
        if(v.game.say_seat!=MP_NONE&&v.game.now<v.game.say_until){swt_ack(&v);continue;}
        if(!actions&&mpw_player_turn(&v.game)&&mpw_caught_up(&v.game)&&!v.game.night&&v.game.s.wait_kind==MP_ASK_SPEAK){
            for(unsigned i=1;i<v.game.s.n;i++)if(!v.game.gone[i]){
                adjacent(&v,i);if(swt_near(&v)==i){swt_open_talk(&v,i);if(v.panel==SWT_TALK)break;}
            }
            if(v.panel==SWT_TALK){swt_draw(&v,0,capture);press(&v,SWT_A);actions++;}
        }
        swt_tick(&v,0);
    }
    assert(actions&&v.game.over&&v.game.s.done&&v.active);
    while(v.game.nnote)swt_ack(&v);
    press(&v,SWT_Y);assert(v.panel==SWT_JOURNAL);press(&v,SWT_Y);assert(v.journal.truth);
    swt_draw(&v,1,capture);press(&v,SWT_B);press(&v,SWT_B);assert(!v.active);
    assert(!memcmp(original,ram,sizeof(ram))&&draws>=4);
    assert(swt_begin(&v,ram,0,"Neko",5,7));press(&v,SWT_START);press(&v,SWT_B);assert(!v.active);
    memset(ram+0xE600,0,0x1A00);assert(!swt_begin(&v,ram,0,"",0,8)&&!v.active);
    fixture();ram[0xED]=0x80;assert(!swt_begin(&v,ram,0,"",0,8));
    /* A shop's lone host offers the real residents of the immediately
     * preceding town; the host is unique even if his object slot was reused. */
    fixture();SwRosterCache cache={0};swt_observe(&cache,ram);
    memset(ram+0xE600,0,0x1A00);ram[0xDC]=2;actor(3,MP_NEKO_KIND,160,160);swt_observe(&cache,ram);
    memcpy(original,ram,sizeof(ram));
    assert(!swt_begin(&v,ram,0,"Neko",3,7));
    assert(swt_begin_nearby(&v,ram,&cache,0,"Neko",3,7));
    assert(v.city.city_map==257&&v.game.s.n==10&&v.game.seat_obj[9]==16&&!strcmp(v.game.s.seat[9].name,"Neko"));
    assert(!memcmp(ram,original,sizeof(ram)));
    ram[0xDC]=3;memset(ram+0xE600,0,0x1A00);swt_observe(&cache,ram);
    assert(!swt_begin_nearby(&v,ram,&cache,0,"",0,7)); /* no stale town across another map */
    puts("PASS WFC town: 64 seeds, actual resident seats, unique connected spawns, controller/journal, full match, safe exit");return 0;
}
