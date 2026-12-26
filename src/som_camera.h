#ifndef FLXTR_SOM_CAMERA_H
#define FLXTR_SOM_CAMERA_H
/* Automatic camera: zooms, pans and zooms out on the finished picture.
 * Reads WRAM and VRAM only; it never writes game memory and never presses
 * a button. The HUD, dialogue windows and ring titles are the game's BG3
 * layer: their exact pixels are saved before the world is scaled and put
 * back after it, so text is never scaled, cropped or panned off screen.
 *
 * Crisp pixels: a settled shot is 1x, 1.5x or 2x. 1x and 2x fit the normal
 * 256x224 picture; 1.5x is drawn into 512x448, where a game pixel is exactly
 * 3x3 and text 2x2 (`hd`). The short easing between passes other sizes.
 * Shots: IDLE = 2x on the lead after 10 s standing still. With hd allowed,
 * TALK and FIGHT are 1.5x; without it TALK is 2x and fights stay wide. A
 * governor (som_cam_govern) turns hd off when the frames get slower.
 * Menus and choices ease out fast; fades, mode 7 and map changes cut. */
#include <stdint.h>
#include <string.h>
#include "som_director.h"
#define SOM_CAM_W 256
#define SOM_CAM_H 224
/* The camera's active world view is 5:4 (256x204.8 game pixels). It is
 * resampled into the native 256x224 camera surface; the Steam Link's existing
 * stretch viewport then fills its 16:9 panel. Keep UI pixels outside this
 * transform so HUD and dialogue retain their native geometry. */
#define SOM_CAM_54_Y_SCALE (35.0f/32.0f)
#define SOM_CAM_HUD_TOP 160          /* field: subjects stay above the HUD */
#define SOM_CAM_HUD_UI_TOP 150u      /* verified lower BG3 HUD/message band */
#define SOM_CAM_HUD_OBJ_FIRST 0x1E0u /* live HUD OAM tile range, verified from portraits */
#define SOM_CAM_HUD_OBJ_LAST  0x1FFu
#define SOM_CAM_IDLE_FRAMES 600u
#define SOM_CAM_FIGHT_WAIT 30u
#define SOM_CAM_FIGHT_HOLD 120u
#define SOM_CAM_DEAD 12.0f           /* px the aim may drift before the view follows */
#define SOM_CAM_SOFT 0.75f           /* ordinary shots ease at this share of their old rate */
#define SOM_CAM_MAX_PAN 2.5f         /* px a frame at most while gliding */
#define SOM_CAM_MAX_ZOOM 0.02f       /* zoom a frame at most while gliding */
#define SOM_CAM_TALK_HOLD 45u
/* Calmer fights (player, 2026-12-11: "it needs a cooldown, and to
 * interpolate between player and enemy while fighting and its own targeting
 * camera"). */
#define SOM_CAM_EVENT_COOL 90u       /* frames between two event cuts (arrival, K.O. exempt) */
#define SOM_CAM_CUT_COOL 60u         /* a free shot change waits this long after the last cut */
#define SOM_CAM_TARGET_HOLD 90u      /* the camera's target is kept at least this long */
#define SOM_CAM_DUEL_HERO 0.6f       /* duel: share of the frame centre on the hero */
#define SOM_CAM_DUEL_FOLLOW 0.08f    /* duel: how fast the centre follows the two, per frame */
#define SOM_CAM_DUEL_ROOM_IN 24      /* px of room around both to zoom in */
#define SOM_CAM_DUEL_ROOM_HOLD 10    /* px of room around both to stay zoomed */
#define SOM_CAM_ZOOM_COOL 90u        /* a duel zooms in again only this long after its last zoom change */
/* The player's own lock (player, 2026-12-26: "when using targeting the camera
 * does not really follow the player? Maybe it should zoom in or out?"): zooms
 * in at once, needs less room, follows closer, and never lets the hero drift
 * far from the middle. Where 1.5x is not affordable (Steam Link) 2x takes its place. */
#define SOM_CAM_LOCK_FOLLOW 0.20f
#define SOM_CAM_LOCK_COOL 30u        /* frames before it zooms in again after a pull-out */
#define SOM_CAM_LOCK_ROOM_IN 14
#define SOM_CAM_LOCK_ROOM_HOLD 5
#define SOM_CAM_LOCK_LEASH 0.45f     /* of half the view: the hero is never further from its middle */
#define SOM_CAM_LOCK_PAN 4.0f
#define SOM_CAM_FAST_FRAMES 20u      /* frames of quick pull-out when a subject nears the edge */
/* Foe memory (player, 2026-12-02: the camera "does not know of the enemy
 * cache"; make the WFC camera more stable). A monster missing for a frame
 * or two (hit flash, no-hit flag, a step off screen) stays a foe this many
 * frames at its last map spot, so the foe count, the fight and the K.O.
 * and kill events do not flicker. A real death (HP 0, dead bit) drops at
 * once. The foe the camera frames is kept until another is clearly nearer. */
#define SOM_CAM_FOE_GRACE 20u
#define SOM_CAM_FOE_SLOTS 3u
typedef struct {int wx,wy,layer;unsigned lost;uint8_t live;} SomCamFoe;
/* Look room from the map (player, 2026-12-02: "add the tile part too"):
 * a shot on the hero alone leans toward open ground, away from walls,
 * read from the live collision map (7F:0000 tile ids, 7F:B800 attributes,
 * the same tables som_env_interact.h probes). Read once a beat. */
#define SOM_CAM_LOOK_REACH 5         /* tiles looked at on each side */
#define SOM_CAM_LOOK_SHARE 0.5f      /* of a sixth of the view, at most */
#define SOM_CAM_WRAM 0x20000u
/* A cached HUD mask is safe only on the same native map and outside an active
 * native event/window. Callers invalidate it on map changes and reset. */
static inline int som_cam_hud_mask_reusable(int valid,unsigned cached_map,
                                            unsigned current_map,int event_active){
    return valid&&cached_map==current_map&&!event_active;
}
/* The shots are the director's (som_director.h); the old names stay. */
#define SOM_SHOT_WIDE SOM_DIR_WIDE
#define SOM_SHOT_TALK SOM_DIR_TWO
#define SOM_SHOT_FIGHT SOM_DIR_MEDIUM
#define SOM_SHOT_IDLE SOM_DIR_IDLE
#define SOM_SHOT_WHACK SOM_DIR_PUNCH
#define SOM_SHOT_COUNT SOM_DIR_SHOTS
#define som_shot_names som_dir_names
#define SOM_CAM_BARS 14.0f            /* letterbox rows at the top and bottom, punch-ins and arrivals */
typedef struct {
    float zoom,cx,cy;                /* view centre, screen pixels */
    float want_zoom,want_cx,want_cy;
    float aim_zoom,aim_cx,aim_cy,at_x,at_y,vx,vy,vz;   /* held aim, free view centre, speeds */
    float last_zoom;
    unsigned fight_seen,fight_hold;
    int hd;                          /* drawing 512x448 now */
    unsigned whack;                  /* frames left of a whacked shot */
    int whack_x,whack_y,whack_layer; /* the map spot it looks at */
    int shot,hero_x,hero_y;
    unsigned map,still,talked,window;      /* window = screen row below the dialogue window, 0 none */
    SomDirector dir;                 /* plans the shots (som_director.h) */
    unsigned long frames;            /* frames the camera has run */
    int arrived;                     /* a new map: the next seen frame establishes */
    unsigned hp,foes,last_window;    /* what the events are read from */
    int finisher,finisher_x,finisher_y,finisher_layer;
    int shake;                       /* frames of shake left */
    float bars;                      /* letterbox rows now */
    float heat;                      /* fighting-game heat: hits and combos, decays */
    int combo_ev,combo_x,combo_y,combo_layer;   /* a combo level was reached on this foe */
    int crash;                       /* a counter: crash zoom */
    unsigned ko;                     /* frames of the K.O. pull-out left */
    unsigned bullet;                 /* game frames of bullet time left; bullet_ev: it began */
    int bullet_ev;
    SomCamFoe foe_track[SOM_CAM_FOE_SLOTS];   /* the foe memory; cleared with the map */
    int focus;                       /* framed foe slot + 1, 0 none */
    float look_x,look_y;             /* open-ground lean, -1..1 each way */
    unsigned long look_at;           /* frame the lean was read */
    unsigned long last_event,last_cut,target_since,zoom_since;   /* cooldown clocks (frames) */
    int lock;                        /* the duel is with the player's own target */
    int duel;                        /* framing the hero and the target together */
    float duel_x,duel_y,duel_zoom;   /* the duel's smoothed centre and its zoom */
    unsigned fast;                   /* frames of quick pull-out left */
    uint8_t own_box;                    /* the text box is ours (som_text_box.h), not on BG3 */
} SomCamera;
typedef struct {uint32_t at,ink;} SomCamPixel;

static inline void som_cam_reset(SomCamera *c){
    const SomDirector keep=c->dir;const unsigned long frames=c->frames;
    memset(c,0,sizeof(*c));
    c->dir=keep;c->frames=frames;c->arrived=1;
    c->zoom=c->want_zoom=1.0f;c->cx=c->want_cx=128.0f;c->cy=c->want_cy=112.0f;
    c->aim_zoom=c->last_zoom=1.0f;c->aim_cx=128.0f;c->aim_cy=112.0f;
}
static inline unsigned som_cam_u16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
/* An object's body centre on the screen; 0 when it is not visible. */
static inline int som_cam_object(const uint8_t *ram,unsigned base,int *x,int *y){
    const uint8_t *o=ram+base;
    const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
    if(o[0]!=1)return 0;
    *x=(int16_t)(som_cam_u16(o+2)-som_cam_u16(ram+cam));
    *y=(int16_t)(som_cam_u16(o+4)-som_cam_u16(ram+cam+2u))-12;
    return *x>=0&&*x<SOM_CAM_W&&*y>=0&&*y<SOM_CAM_H;
}
typedef struct {int x0,y0,x1,y1,n;} SomCamBox;
static inline void som_cam_add(SomCamBox *b,int x,int y){
    if(!b->n||x<b->x0)b->x0=x;
    if(!b->n||x>b->x1)b->x1=x;
    if(!b->n||y<b->y0)b->y0=y;
    if(!b->n||y>b->y1)b->y1=y;
    b->n++;
}
/* Aim at the box at zoom z if it fits with `margin` around it, inside
 * screen rows top..bottom of the zoomed picture; 0 if it does not. */
static inline int som_cam_aim(SomCamera *c,const SomCamBox *b,float z,int margin,int top,int bottom){
    const float zy=z*SOM_CAM_54_Y_SCALE;
    if((float)(b->x1-b->x0+2*margin)*z>(float)SOM_CAM_W||
       (float)(b->y1-b->y0+2*margin)*zy>(float)(bottom-top))return 0;
    c->want_zoom=z;
    c->want_cx=(float)(b->x0+b->x1)/2.0f;
    c->want_cy=(float)(b->y0+b->y1)/2.0f-((float)(top+bottom)/2.0f-112.0f)/zy;
    return 1;
}
static inline void som_cam_clamp(SomCamera *c);
/* Duel framing: do both subjects fit, with `room` px around them, in the
 * view centred on (px,py) at zoom z (clamped to the picture, rows 4..HUD)? */
static inline int som_cam_duel_fits(const SomCamera *c,float px,float py,float z,
                                    int ax,int ay,int bx,int by,int room){
    SomCamera t=*c;const float zy=z*SOM_CAM_54_Y_SCALE;
    t.zoom=z;t.cx=px;t.cy=py-((float)(4+SOM_CAM_HUD_TOP)/2.0f-112.0f)/zy;
    som_cam_clamp(&t);
    const float l=t.cx-128.0f/z+(float)room,r=t.cx+128.0f/z-(float)room;
    /* positions are body centres: heads and ears stand ~12 px above them */
    const float top=t.cy+(4.0f-112.0f)/zy+(float)room+12.0f,bot=t.cy+((float)SOM_CAM_HUD_TOP-112.0f)/zy-(float)room;
    return (float)ax>=l&&(float)ax<=r&&(float)bx>=l&&(float)bx<=r&&
           (float)ay>=top&&(float)ay<=bot&&(float)by>=top&&(float)by<=bot;
}
static inline void som_cam_clamp(SomCamera *c){
    const float zy=c->zoom*SOM_CAM_54_Y_SCALE;
    const float hw=128.0f/c->zoom,hh=112.0f/zy;
    if(c->cx<hw)c->cx=hw;
    if(c->cx>256.0f-hw)c->cx=256.0f-hw;
    if(c->cy<hh)c->cy=hh;
    if(c->cy>224.0f-hh)c->cy=224.0f-hh;
    /* the world behind the window stays behind it */
    const float low=(float)c->window*(1.0f-1.0f/zy)+hh;
    if(c->window&&c->cy<low)c->cy=low;
}
/* A critical hit killed an enemy ("gets whacked!"): punch in on the spot. */
#define SOM_CAM_WHACK_FRAMES 54u
static inline void som_cam_whack(SomCamera *c,const uint8_t *object){
    c->whack=SOM_CAM_WHACK_FRAMES;
    c->whack_x=(int)som_cam_u16(object+2);c->whack_y=(int)som_cam_u16(object+4)-12;
    c->whack_layer=(object[0x0B]&0x80u)!=0;
}
/* A finisher lands (the proxy says where): punch in on it. */
static inline void som_cam_finisher(SomCamera *c,const uint8_t *object){
    c->finisher=1;
    c->finisher_x=(int)som_cam_u16(object+2);c->finisher_y=(int)som_cam_u16(object+4)-12;
    c->finisher_layer=(object[0x0B]&0x80u)!=0;
}
/* Fighting-game camera input from the proxy (player, 2026-11-27: "add in
 * fighting game camera techniques for fights"): every landed hit shakes the
 * view by its weight and heats the fight (the director cuts tighter when
 * hot); a combo level pushes in on the foe; a counter is a crash zoom. */
static inline void som_cam_impact(SomCamera *c,unsigned damage,unsigned max_hp){
    if(!max_hp)max_hp=1u;
    const int s=(int)(2u+damage*24u/max_hp);
    if(s>c->shake)c->shake=s>10?10:s;
    c->heat+=0.5f+(float)(damage*4u)/(float)max_hp;
    if(c->heat>6.0f)c->heat=6.0f;
}
static inline void som_cam_combo(SomCamera *c,const uint8_t *object){
    c->combo_ev=1;
    c->combo_x=(int)som_cam_u16(object+2);c->combo_y=(int)som_cam_u16(object+4)-12;
    c->combo_layer=(object[0x0B]&0x80u)!=0;
}
/* Bullet time began (the proxy slows the game): close on the hero, bars. */
static inline void som_cam_bullet(SomCamera *c,unsigned game_frames){c->bullet=game_frames;c->bullet_ev=1;}
static inline void som_cam_counter(SomCamera *c,const uint8_t *object){
    som_cam_finisher(c,object);c->crash=1;
}
/* A map spot on screen now (whack, finisher). */
static inline int som_cam_spot(const uint8_t *ram,int wx,int wy,int layer,int *x,int *y){
    const unsigned cam=layer?0xACu:0xA8u;
    *x=(int16_t)(wx-(int)som_cam_u16(ram+cam));*y=(int16_t)(wy-(int)som_cam_u16(ram+cam+2u));
    return *x>=0&&*x<SOM_CAM_W&&*y>=0&&*y<SOM_CAM_H;
}
/* Is the map tile at world pixel (x,y) one a walker can stand on? Outside
 * the map counts as wall. Attribute byte 0 type 3 = solid. */
static inline int som_cam_tile_open(const uint8_t *ram,int x,int y,int layer2){
    const unsigned w=som_cam_u16(ram+0xC0),h=som_cam_u16(ram+0xC2);
    if(x<0||y<0||(unsigned)x>=w||(unsigned)y>=h||x>=2048||y>=2048)return 0;
    const unsigned id=ram[(layer2?0x14000u:0x10000u)+((unsigned)y>>4)*128u+((unsigned)x>>4)];
    return (ram[(layer2?0x1BC00u:0x1B800u)+id*4u]&7u)!=3u;
}
/* Lean toward open ground: open share east minus west, south minus north,
 * over SOM_CAM_LOOK_REACH tiles each way in a 5-tile-wide strip. */
static inline void som_cam_open_ground(const uint8_t *ram,const uint8_t *hero,float *lx,float *ly){
    const int wx=(int)som_cam_u16(hero+2),wy=(int)som_cam_u16(hero+4)-8,l2=(hero[0x0B]&0x80u)!=0;
    int n[4]={0,0,0,0};                               /* east west south north */
    for(int d=1;d<=SOM_CAM_LOOK_REACH;d++)for(int k=-2;k<=2;k++){
        n[0]+=som_cam_tile_open(ram,wx+16*d,wy+16*k,l2);
        n[1]+=som_cam_tile_open(ram,wx-16*d,wy+16*k,l2);
        n[2]+=som_cam_tile_open(ram,wx+16*k,wy+16*d,l2);
        n[3]+=som_cam_tile_open(ram,wx+16*k,wy-16*d,l2);
    }
    const float all=(float)(5*SOM_CAM_LOOK_REACH);
    *lx=(float)(n[0]-n[1])/all;*ly=(float)(n[2]-n[3])/all;
}
/* One frame. `lead` = the hero being followed; `busy` = our own menus.
 * The director (som_director.h) picks the shot of each beat; this plays it:
 * the subjects of the shot, its zoom and how fast the view eases there. */
static inline int som_cam_frame_target(SomCamera *c,const uint8_t *ram,unsigned lead,int busy,int allow_hd,int target_slot){
    const unsigned map=som_cam_u16(ram+0xDC);
    c->frames++;
    /* 8F = a palette fade; E4 2/4 = transitions and mode 7 */
    if(ram[0xE4]!=1||ram[0xE6]!=0x0F||(ram[0x29]&7u)==7u||map!=c->map){
        som_cam_reset(c);c->map=map;
        return SOM_SHOT_WIDE;
    }
    int hx=0,hy=0,x,y;
    const int seen=lead<3u&&som_cam_object(ram,0xE000u+0x200u*lead,&hx,&hy);
    const uint8_t *hero=ram+0xE000u+0x200u*(lead<3u?lead:0u);
    const int wx=(int)som_cam_u16(hero+2),wy=(int)som_cam_u16(hero+4);
    c->still=(wx==c->hero_x&&wy==c->hero_y)?c->still+1u:0u;
    c->hero_x=wx;c->hero_y=wy;
    const int choice=ram[0xA170]==0x5A||ram[0xA170]==0x5F||(ram[0x1D00]&0x80u);
    const float mid=allow_hd?1.5f:2.0f;            /* the medium zoom we can afford */
    /* ---- subjects ---- */
    SomCamBox lead_box,talk_box,speaker,all,party,foe,lead_foe;
    memset(&lead_box,0,sizeof(lead_box));
    if(seen)som_cam_add(&lead_box,hx,hy);
    talk_box=lead_box;all=lead_box;party=lead_box;memset(&speaker,0,sizeof(speaker));
    memset(&foe,0,sizeof(foe));lead_foe=lead_box;
    const int talking=seen&&(ram[0xD0]&0x80u)&&!choice&&c->window;
    if(talking){
        const unsigned who=som_cam_u16(ram+0x3A);
        if(who>=0x600u&&who<0x1800u&&!(who&0x1FFu)&&som_cam_object(ram,0xE000u+who,&x,&y)){
            som_cam_add(&talk_box,x,y);som_cam_add(&speaker,x,y);
        }
    }
    unsigned foes=0;long best=-1;
    int fx[SOM_CAM_FOE_SLOTS],fy[SOM_CAM_FOE_SLOTS];long fd[SOM_CAM_FOE_SLOTS];
    int pick=-1;
    for(unsigned i=0;i<SOM_CAM_FOE_SLOTS;i++){
        SomCamFoe *t=&c->foe_track[i];
        const uint8_t *m=ram+0xE600u+0x200u*i;
        const unsigned st=som_cam_u16(m+0x190);
        fd[i]=-1;
        if(ram[0xD0]!=0){t->live=0;continue;}         /* events: no fight to frame */
        if(m[0x180]<0x80u&&!(st&0x8400u)&&som_cam_u16(m+0x182)&&
           som_cam_object(ram,0xE600u+0x200u*i,&x,&y)){
            t->wx=(int)som_cam_u16(m+2);t->wy=(int)som_cam_u16(m+4)-12;
            t->layer=(m[0x0B]&0x80u)!=0;t->lost=0;t->live=1;
        }else if(t->live&&(m[0]!=1||m[0x180]>=0x80u||(st&0x8000u)||!som_cam_u16(m+0x182)||
                           ++t->lost>SOM_CAM_FOE_GRACE)){
            t->live=0;                                 /* gone for real, or for too long */
        }else if(!t->live||!som_cam_spot(ram,t->wx,t->wy,t->layer,&x,&y)){
            if(t->live)foes++;                         /* still a foe, just not framed */
            continue;
        }
        if(!t->live)continue;
        foes++;
        som_cam_add(&all,x,y);
        fx[i]=x;fy[i]=y;fd[i]=(long)(x-hx)*(x-hx)+(long)(y-hy)*(y-hy);
        if(best<0||fd[i]<best){best=fd[i];pick=(int)i;}
    }
    /* The camera's own target: kept SOM_CAM_TARGET_HOLD frames, after that
     * only a foe twice as near takes it; a lost target is replaced at once. */
    if(c->focus&&fd[c->focus-1]>=0&&
       (c->frames-c->target_since<SOM_CAM_TARGET_HOLD||fd[c->focus-1]<=best*4l))pick=c->focus-1;
    if(pick+1!=c->focus)c->target_since=c->frames;
    c->focus=pick+1;
    if(pick>=0){best=fd[pick];som_cam_add(&foe,fx[pick],fy[pick]);}
    /* The proxy supplies a validated combat lock; never substitute a nearer foe. */
    int locked=0;
    if(seen&&ram[0xD0]==0&&target_slot>=0&&target_slot<3){
        const unsigned base=0xE600u+0x200u*(unsigned)target_slot;
        const uint8_t *m=ram+base;
        if(m[0x180]<0x80u&&!(som_cam_u16(m+0x190)&0x8400u)&&som_cam_u16(m+0x182)&&
           !((m[0x0B]^hero[0x0B])&0x80u)&&som_cam_object(ram,base,&x,&y)){
            memset(&foe,0,sizeof(foe));som_cam_add(&foe,x,y);locked=1;
        }else if(fd[target_slot]>=0&&c->foe_track[target_slot].layer==((hero[0x0B]&0x80u)!=0)){
            /* just hit, it cannot be touched for a moment: still the target, where it was */
            memset(&foe,0,sizeof(foe));som_cam_add(&foe,fx[target_slot],fy[target_slot]);locked=1;
        }
    }
    if(foe.n){lead_foe=lead_box;som_cam_add(&lead_foe,foe.x0,foe.y0);}
    for(unsigned i=0;i<3u;i++)
        if(i!=lead&&som_cam_object(ram,0xE000u+0x200u*i,&x,&y)){som_cam_add(&all,x,y);som_cam_add(&party,x,y);}
    c->fight_seen=foes?c->fight_seen+1u:0u;
    const int fight_was=c->fight_hold!=0;
    if(c->fight_seen>=SOM_CAM_FIGHT_WAIT)c->fight_hold=SOM_CAM_FIGHT_HOLD;
    else if(c->fight_hold)c->fight_hold--;
    /* ---- what fits ---- */
    SomCamera t=*c;
    uint16_t fits=SOM_DIR_BIT(SOM_DIR_WIDE)|SOM_DIR_BIT(SOM_DIR_PULL);
    #define SOM_FITS(s,b,z,m,top,bot) if((b).n&&som_cam_aim(&t,&(b),(z),(m),(top),(bot)))fits|=SOM_DIR_BIT(s)
    if(seen){
        SOM_FITS(SOM_DIR_CLOSE,lead_box,2.0f,16,8,SOM_CAM_HUD_TOP);
        SOM_FITS(SOM_DIR_IDLE,lead_box,2.0f,16,8,SOM_CAM_HUD_TOP);
        SOM_FITS(SOM_DIR_ESTABLISH,lead_box,2.0f,16,8,SOM_CAM_HUD_TOP);
        if(allow_hd){
            SOM_FITS(SOM_DIR_MEDIUM,all,1.5f,14,4,SOM_CAM_HUD_TOP);
            SOM_FITS(SOM_DIR_LEAD,lead_foe,1.5f,18,4,SOM_CAM_HUD_TOP);
            if(party.n>1)SOM_FITS(SOM_DIR_PARTY,party,1.5f,16,4,SOM_CAM_HUD_TOP);
        }
        SOM_FITS(SOM_DIR_FOE,foe,2.0f,14,8,SOM_CAM_HUD_TOP);
        if(talking){
            SOM_FITS(SOM_DIR_TWO,talk_box,mid,16,72,216);
            SOM_FITS(SOM_DIR_SPEAKER,speaker,2.0f,16,72,216);
        }
    }
    #undef SOM_FITS
    /* ---- the scene and its events ---- */
    SomDirScene sc;memset(&sc,0,sizeof(sc));
    sc.fits=fits;sc.still=c->still>=SOM_CAM_IDLE_FRAMES;
    if(talking)c->talked=SOM_CAM_TALK_HOLD;
    else if(c->talked&&!(seen&&!busy&&!choice&&ram[0x7D]!=1))c->talked=0;
    else if(c->talked)c->talked--;
    if(!seen||busy||choice||ram[0x7D]==1)sc.scene=SOM_DIR_HOLD;
    else if(talking||c->talked)sc.scene=SOM_DIR_TALK;
    else if(c->fight_hold)sc.scene=SOM_DIR_FIGHT;
    else sc.scene=SOM_DIR_PEACE;
    if(sc.scene==SOM_DIR_TALK&&!talking)sc.fits|=SOM_DIR_BIT(SOM_DIR_TWO)|SOM_DIR_BIT(SOM_DIR_SPEAKER);
    c->heat*=0.985f;
    sc.intensity=(int)foes+(best>=0&&best<40*40?1:0)-1+(int)(c->heat*0.5f);
    const unsigned hp=som_cam_u16(hero+0x182),hp_max=som_cam_u16(hero+0x184);
    int ev=SOM_DIR_EV_NONE;
    if(c->arrived&&seen&&(sc.scene==SOM_DIR_TALK||ram[0xD0]))c->arrived=0;  /* arriving into a talk or event: no pull-out */
    if(c->arrived&&seen&&(sc.scene==SOM_DIR_PEACE||sc.scene==SOM_DIR_FIGHT)){c->arrived=0;ev=SOM_DIR_EV_ARRIVE;}
    else if(c->whack==SOM_CAM_WHACK_FRAMES)ev=SOM_DIR_EV_WHACK;
    else if(c->bullet_ev)ev=SOM_DIR_EV_BULLET;
    else if(c->finisher)ev=SOM_DIR_EV_FINISHER;
    else if(c->combo_ev&&sc.scene==SOM_DIR_FIGHT)ev=SOM_DIR_EV_COMBO;
    else if(c->foes&&!foes&&c->fight_hold&&!c->whack)ev=SOM_DIR_EV_KO;
    else if(seen&&c->hp&&hp<c->hp&&hp_max&&(c->hp-hp)*8u>=hp_max)ev=SOM_DIR_EV_HURT;
    else if(!fight_was&&c->fight_hold&&sc.scene==SOM_DIR_FIGHT)ev=SOM_DIR_EV_FIGHT;
    else if(c->foes>foes&&sc.scene==SOM_DIR_FIGHT)ev=SOM_DIR_EV_KILL;
    else if(talking&&!c->last_window)ev=SOM_DIR_EV_LINE;
    if(ev==SOM_DIR_EV_ARRIVE&&!(fits&SOM_DIR_BIT(SOM_DIR_ESTABLISH)))ev=SOM_DIR_EV_NONE;
    /* Cooldown: one event cut, then quiet for SOM_CAM_EVENT_COOL frames. */
    if(ev!=SOM_DIR_EV_NONE&&ev!=SOM_DIR_EV_ARRIVE&&ev!=SOM_DIR_EV_KO&&
       c->last_event&&c->frames-c->last_event<SOM_CAM_EVENT_COOL)ev=SOM_DIR_EV_NONE;
    if(ev!=SOM_DIR_EV_NONE)c->last_event=c->frames;
    c->hp=hp;c->foes=foes;c->last_window=c->window;
    c->combo_ev=0;c->bullet_ev=0;
    if(c->bullet)c->bullet--;
    if(ev!=SOM_DIR_EV_NONE){
        if(ev==SOM_DIR_EV_WHACK||ev==SOM_DIR_EV_FINISHER)c->shake=c->crash?16:12;
        if(ev==SOM_DIR_EV_KO)c->ko=2u*SOM_DIR_BEAT;
        if(ev==SOM_DIR_EV_COMBO&&som_cam_spot(ram,c->combo_x,c->combo_y,c->combo_layer,&x,&y)){
            memset(&foe,0,sizeof(foe));som_cam_add(&foe,x,y);   /* the combo's foe */
        }
        if(ev==SOM_DIR_EV_HURT)c->shake=6;
        som_dir_event(&c->dir,ev,&sc,c->frames);
        if(ev==SOM_DIR_EV_ARRIVE&&som_cam_aim(c,&lead_box,2.0f,16,8,SOM_CAM_HUD_TOP)){
            /* cut in close on arrival, the beat pulls out slowly from there */
            c->zoom=2.0f;c->vz=0.0f;c->at_x=c->want_cx;c->at_y=c->want_cy;c->vx=c->vy=0.0f;
        }
    }
    if(c->whack)c->whack--;
    if(seen&&(c->look_at==0||c->frames-c->look_at>=SOM_DIR_BEAT)){
        som_cam_open_ground(ram,hero,&c->look_x,&c->look_y);c->look_at=c->frames;
    }
    int shot=(int)som_dir_frame(&c->dir,&sc,c->frames);
    /* Cooldown: a free change waits SOM_CAM_CUT_COOL frames after the last cut
     * while the old shot still works; events, menus and the big shots do not. */
    if(shot!=c->shot&&ev==SOM_DIR_EV_NONE&&c->frames-c->last_cut<SOM_CAM_CUT_COOL&&
       sc.scene!=SOM_DIR_HOLD&&c->shot!=SOM_DIR_PUNCH&&c->shot!=SOM_DIR_PULL&&
       c->shot!=SOM_DIR_ESTABLISH&&(sc.fits>>c->shot&1u))shot=c->shot;
    /* ---- play the shot: its subject, its zoom ---- */
    c->want_zoom=1.0f;
    int aimed=0;
    float quick=0.10f;
    switch(shot){
    case SOM_DIR_ESTABLISH:aimed=1;c->want_zoom=1.0f;quick=0.035f;break;
    case SOM_DIR_MEDIUM:   aimed=som_cam_aim(c,&all,1.5f,c->shot==shot?10:14,4,SOM_CAM_HUD_TOP);break;
    case SOM_DIR_LEAD:
        aimed=som_cam_aim(c,&lead_foe,1.5f,18,4,SOM_CAM_HUD_TOP);
        if(aimed&&foe.n){                    /* the hero on a third, looking into the room */
            const float room=SOM_CAM_W/(6.0f*c->want_zoom);
            c->want_cx+=foe.x0>=hx?room*0.5f:-room*0.5f;
        }
        break;
    case SOM_DIR_CLOSE:    aimed=som_cam_aim(c,&lead_box,2.0f,16,8,SOM_CAM_HUD_TOP);quick=0.14f;break;
    case SOM_DIR_FOE:      aimed=som_cam_aim(c,&foe,2.0f,14,8,SOM_CAM_HUD_TOP);quick=0.14f;break;
    case SOM_DIR_PARTY:    aimed=som_cam_aim(c,&party,1.5f,16,4,SOM_CAM_HUD_TOP);quick=0.07f;break;
    case SOM_DIR_TWO:      aimed=som_cam_aim(c,&talk_box,mid,16,72,216);quick=0.08f;break;
    case SOM_DIR_SPEAKER:  aimed=som_cam_aim(c,speaker.n?&speaker:&talk_box,2.0f,16,72,216);quick=0.09f;break;
    case SOM_DIR_IDLE:     aimed=som_cam_aim(c,&lead_box,2.0f,16,8,SOM_CAM_HUD_TOP);quick=0.05f;break;
    case SOM_DIR_PUNCH:{
        SomCamBox spot;memset(&spot,0,sizeof(spot));
        const int fin=c->finisher||(!c->whack&&c->finisher_x);
        if(fin?som_cam_spot(ram,c->finisher_x,c->finisher_y,c->finisher_layer,&x,&y):
               som_cam_spot(ram,c->whack_x,c->whack_y,c->whack_layer,&x,&y))som_cam_add(&spot,x,y);
        else if(foe.n)spot=foe;
        aimed=spot.n&&som_cam_aim(c,&spot,2.0f,12,8,SOM_CAM_HUD_TOP);quick=c->crash?0.5f:0.32f;
        break;}
    case SOM_DIR_PULL:     aimed=1;c->want_zoom=1.0f;quick=c->ko?0.045f:0.22f;break;   /* K.O.: slow */
    default:break;
    }
    /* The duel: in a fight the view sits between the hero and the target
     * (SOM_CAM_DUEL_HERO toward the hero) and glides with them instead of
     * cutting between their close-ups. The zoom holds while both fit, drops
     * at once (quickly, not instantly) when one nears the edge, and comes back
     * only after SOM_CAM_ZOOM_COOL frames. The player's lock is always a duel,
     * also over cinematic shots; otherwise punch-ins, arrivals, the K.O. and
     * bullet time keep their own shot. */
    const int calm=!busy&&!choice&&ram[0x7D]!=1&&ram[0xD0]==0;
    const int lock_frame=seen&&target_slot>=0&&target_slot<3&&calm;
    const int cinematic=shot==SOM_DIR_PUNCH||shot==SOM_DIR_ESTABLISH||c->ko||
                        (c->bullet&&shot==SOM_DIR_CLOSE);
    int duel=0;
    if(seen&&calm&&foe.n&&(lock_frame?locked:(sc.scene==SOM_DIR_FIGHT&&!cinematic))){
        const int tx=foe.x0,ty=foe.y0;
        const float px=(float)hx+(float)(tx-hx)*(1.0f-SOM_CAM_DUEL_HERO);
        const float py=(float)hy+(float)(ty-hy)*(1.0f-SOM_CAM_DUEL_HERO);
        if(!c->duel){
            c->duel_x=px;c->duel_y=py;c->duel_zoom=c->zoom>1.0f?c->aim_zoom:1.0f;
            c->zoom_since=c->frames;
        }else{
            const float follow=lock_frame?SOM_CAM_LOCK_FOLLOW:SOM_CAM_DUEL_FOLLOW;
            c->duel_x+=(px-c->duel_x)*follow;
            c->duel_y+=(py-c->duel_y)*follow;
        }
        if(lock_frame&&!c->lock)c->zoom_since=c->frames>SOM_CAM_LOCK_COOL?c->frames-SOM_CAM_LOCK_COOL:0u;   /* R1: closer now */
        const float levels[2]={2.0f,allow_hd?1.5f:2.0f};
        float in=1.0f,hold=1.0f;
        for(int i=1;i>=0;i--){
            const int near=lock_frame&&(i==1||!allow_hd);       /* 2x beside 1.5x is for two who stand close */
            if(som_cam_duel_fits(c,c->duel_x,c->duel_y,levels[i],hx,hy,tx,ty,near?SOM_CAM_LOCK_ROOM_IN:SOM_CAM_DUEL_ROOM_IN))in=levels[i];
            if(som_cam_duel_fits(c,c->duel_x,c->duel_y,levels[i],hx,hy,tx,ty,near?SOM_CAM_LOCK_ROOM_HOLD:SOM_CAM_DUEL_ROOM_HOLD))hold=levels[i];
        }
        if(!allow_hd&&c->duel_zoom==1.5f)c->duel_zoom=hold;
        if(c->duel_zoom>hold){c->duel_zoom=hold;c->zoom_since=c->frames;c->fast=SOM_CAM_FAST_FRAMES;}
        else if(in>c->duel_zoom&&c->frames-c->zoom_since>=(lock_frame?SOM_CAM_LOCK_COOL:SOM_CAM_ZOOM_COOL)){c->duel_zoom=in;c->zoom_since=c->frames;}
        c->want_zoom=c->duel_zoom;c->want_cx=c->duel_x;
        c->want_cy=c->duel_y-((float)(4+SOM_CAM_HUD_TOP)/2.0f-112.0f)/(c->duel_zoom*SOM_CAM_54_Y_SCALE);
        aimed=1;duel=1;shot=c->duel_zoom>1.0f?SOM_DIR_LEAD:SOM_DIR_WIDE;quick=0.10f;
        /* a lunge ahead of the glide: hurry, never crop for long */
        if(c->zoom>1.0f){
            const float l=c->cx-128.0f/c->zoom,r=c->cx+128.0f/c->zoom;
            const float zy=c->zoom*SOM_CAM_54_Y_SCALE,t=c->cy-112.0f/zy,b=c->cy+112.0f/zy;
            if(hx<l||hx>r||tx<l||tx>r||hy<t||hy>b||ty<t||ty>b)c->fast=SOM_CAM_FAST_FRAMES;
        }
    }else if(lock_frame){          /* locked on a foe the picture does not show: wide */
        aimed=0;shot=SOM_DIR_WIDE;c->want_zoom=1.0f;quick=0.14f;
    }
    c->duel=duel;c->lock=lock_frame&&duel;
    if(aimed&&(shot==SOM_DIR_CLOSE||shot==SOM_DIR_IDLE||
               (shot==SOM_DIR_LEAD&&!foe.n))){        /* the hero alone: room toward open ground */
        const float room=SOM_CAM_W/(6.0f*c->want_zoom)*SOM_CAM_LOOK_SHARE;
        c->want_cx+=c->look_x*room;c->want_cy+=c->look_y*room*0.6f;
    }
    c->finisher=0;
    if(shot!=SOM_DIR_PUNCH)c->crash=0;
    if(c->ko)c->ko--;
    if(!aimed&&shot!=SOM_DIR_WIDE){shot=SOM_DIR_WIDE;c->want_zoom=1.0f;}
    if(shot==SOM_DIR_WIDE&&(busy||choice||ram[0x7D]==1))quick=0.35f;
    /* The aim moves only when it must: a new shot or a drift past the dead zone. */
    const float dx=c->want_cx-c->aim_cx,dy=c->want_cy-c->aim_cy;
    if(c->want_zoom>1.0f){
        const int fresh=shot!=c->shot;
        if(fresh||duel||dx>SOM_CAM_DEAD||dx<-SOM_CAM_DEAD)c->aim_cx=c->want_cx;   /* the duel is smoothed already */
        if(fresh||duel||dy>SOM_CAM_DEAD||dy<-SOM_CAM_DEAD)c->aim_cy=c->want_cy;
        c->aim_zoom=c->want_zoom;
        SomCamera t2=*c;                 /* only where the view can go */
        t2.zoom=c->aim_zoom;t2.cx=c->aim_cx;t2.cy=c->aim_cy;
        som_cam_clamp(&t2);c->aim_cx=t2.cx;c->aim_cy=t2.cy;
        if(c->zoom<=1.0f){c->at_x=c->aim_cx;c->at_y=c->aim_cy;c->vx=c->vy=0.0f;}
        if(c->aim_zoom==1.5f)c->hd=1;
    }else c->aim_zoom=1.0f;
    if(!allow_hd||shot==SOM_DIR_PUNCH)c->hd=0;
    /* Critically damped: soft start, soft stop, then exactly on the mark.
     * Smoother (player, 2026-11-27: "camera needs smoother transitions"):
     * the ordinary shots ease at SOM_CAM_SOFT of their old rate, and a
     * glide never moves faster than SOM_CAM_MAX_PAN px / SOM_CAM_MAX_ZOOM
     * zoom a frame, so a far new shot travels instead of whipping across.
     * Punch-ins and K.O. pulls keep their snap; menus clear as fast. */
    if(c->fast){c->fast--;quick=0.30f;}
    const int snap=shot==SOM_DIR_PUNCH||(shot==SOM_DIR_PULL&&!c->ko)||
                   (shot==SOM_DIR_WIDE&&quick>=0.35f)||quick>=0.30f;
    if(!snap&&quick>0.06f)quick*=SOM_CAM_SOFT;     /* the slow ones (idle, arrival) stay as they were */
    c->vz+=(c->aim_zoom-c->zoom)*quick*quick-2.0f*quick*c->vz;
    if(!snap)c->vz=c->vz>SOM_CAM_MAX_ZOOM?SOM_CAM_MAX_ZOOM:c->vz<-SOM_CAM_MAX_ZOOM?-SOM_CAM_MAX_ZOOM:c->vz;
    c->zoom+=c->vz;
    if(c->aim_zoom-c->zoom<.004f&&c->zoom-c->aim_zoom<.004f){c->zoom=c->aim_zoom;c->vz=0.0f;}
    const float wp=shot==SOM_DIR_PUNCH?0.14f:c->lock?0.24f:duel?(quick>=0.30f?0.20f:0.12f):0.045f;
    c->vx+=(c->aim_cx-c->at_x)*wp*wp-2.0f*wp*c->vx;
    c->vy+=(c->aim_cy-c->at_y)*wp*wp-2.0f*wp*c->vy;
    if(!snap){
        const float pan=c->lock?SOM_CAM_LOCK_PAN:SOM_CAM_MAX_PAN;
        c->vx=c->vx>pan?pan:c->vx<-pan?-pan:c->vx;
        c->vy=c->vy>pan?pan:c->vy<-pan?-pan:c->vy;
    }
    c->at_x+=c->vx;c->at_y+=c->vy;
    if(c->lock&&c->zoom==c->aim_zoom&&c->zoom>1.0f){            /* the hero on his leash */
        const float lx=128.0f/c->zoom*SOM_CAM_LOCK_LEASH;
        if((float)hx<c->at_x-lx)c->at_x=(float)hx+lx;
        if((float)hx>c->at_x+lx)c->at_x=(float)hx-lx;
    }
    c->cx=c->at_x;c->cy=c->at_y;
    if(c->zoom<=1.0f){c->zoom=1.0f;c->vz=0.0f;c->cx=128.0f;c->cy=112.0f;}
    if(c->zoom==1.0f||c->zoom==2.0f)c->hd=0;
    /* Shake: whole game pixels, alternating, dying out (only when zoomed). */
    if(c->shake){
        c->shake--;
        if(c->zoom>1.0f){
            const float a=c->shake>6?2.0f:1.0f;
            c->cx+=(c->shake&1)?a:-a;c->cy+=(c->shake&2)?a*0.5f:-a*0.5f;
        }
    }
    /* Letterbox for the big moments. */
    const float bars=shot==SOM_DIR_PUNCH||shot==SOM_DIR_ESTABLISH||c->ko||c->bullet?SOM_CAM_BARS:0.0f;
    c->bars+=(bars-c->bars)*0.10f;
    if(c->bars<0.5f&&bars==0.0f)c->bars=0.0f;
    som_cam_clamp(c);
    if(shot!=c->shot)c->last_cut=c->frames;
    c->shot=shot;
    return shot;
}
/* Compatibility entry point for callers without a combat lock. */
static inline int som_cam_frame(SomCamera *c,const uint8_t *ram,unsigned lead,int busy,int allow_hd){
    return som_cam_frame_target(c,ram,lead,busy,allow_hd,-1);
}
/* Letterbox rows now (whole rows of the 256x224 picture). */
static inline unsigned som_cam_bars(const SomCamera *c){return (unsigned)(c->bars+0.5f);}
static inline int som_cam_active(const SomCamera *c){return c->zoom>1.004f;}
/* hd costs four times the pixels. Average the time between frames with and
 * without it; after a second of hd that is clearly slower, say so (once). */
typedef struct {float base,hd;unsigned base_n,hd_n;int off;} SomCamGovern;
static inline int som_cam_govern(SomCamGovern *g,int hd,float ms){
    if(g->off||ms<=0.0f||ms>100.0f)return 0;
    float *avg=hd?&g->hd:&g->base;
    unsigned *n=hd?&g->hd_n:&g->base_n;
    ++*n;
    *avg+=(ms-*avg)/(float)(*n<120u?*n:120u);
    if(hd&&g->hd_n>=90u&&g->base_n>=60u&&g->hd>g->base+3.0f&&g->hd>18.0f){g->off=1;return 1;}
    return 0;
}
/* First source column/row of the view, in 16.16: a settled shot starts on a
 * whole output pixel, so its blocks are all the same size. */
static inline int32_t som_cam_start_zoom(const SomCamera *c,float centre,float half,float grid,float zoom){
    float at=centre-half/zoom;
    if(c->zoom==c->aim_zoom){
        const float n=zoom*grid;           /* output pixels per game pixel */
        at=(float)(int)(at*n+0.5f)/n;
    }
    return (int32_t)(at*65536.0f+0.5f);
}
static inline int32_t som_cam_start(const SomCamera *c,float centre,float half,float grid){
    return som_cam_start_zoom(c,centre,half,grid,c->zoom);
}
/* Where an unzoomed screen point is now (speech bubbles follow the hero). */
static inline void som_cam_point(const SomCamera *c,int *x,int *y){
    if(*x<0||*y<0)return;
    *x=(int)(((float)*x-c->cx)*c->zoom+128.0f);
    *y=(int)(((float)*y-c->cy)*c->zoom*SOM_CAM_54_Y_SCALE+112.0f);
    if(*x<0)*x=0;
    if(*x>255)*x=255;
    if(*y<0)*y=0;
    if(*y>223)*y=223;
}
static inline uint32_t som_cam_get(const uint8_t *px,uint32_t at,unsigned bytes){
    uint32_t v=0;memcpy(&v,px+at,bytes);return v;
}
/* A field message box (item found, spell name): BG3 rows 1-8 hold tiles
 * exactly while it is up. The HUD lift scrolls BG3, so the game draws the
 * box `scroll` lines too high, off the top: it is drawn again where it
 * belongs from VRAM and the palette shadow 7E:0600. */
static inline int som_cam_box_up(const uint8_t *ram,const uint8_t *vram){
    if(ram[0xD0]!=0||som_cam_u16(ram+0x40)==0)return 0;
    const unsigned tm=0xB000u+((ram[0xE8]&1u)?0x800u:0u);
    for(unsigned i=32u;i<9u*32u;i++)if(som_cam_u16(vram+tm+2u*i))return 1;
    return 0;
}
/* The misplaced part of the box, on the 256x224 picture: ground from just
 * below it. Only the rows the box really inks (a box of one line reaches row
 * 9 or so): mirroring all rows up to 72 - scroll showed under and around the
 * box, over half the screen when zoomed (player, 2026-11-25). */
static inline void som_cam_box_erase(const uint8_t *ram,const uint8_t *vram,uint8_t *px,size_t pitch,unsigned bytes){
    const unsigned tm=0xB000u+((ram[0xE8]&1u)?0x800u:0u),scroll=som_cam_u16(ram+0x40);
    unsigned rows=0;
    for(unsigned y=0;y+scroll+1u<72u;y++){
        const unsigned v=y+scroll+1u;
        for(unsigned col=0;col<32u;col++){
            const unsigned w=som_cam_u16(vram+tm+2u*((v>>3)*32u+col));
            if(!w)continue;
            const unsigned ty=(w&0x8000u)?7u-(v&7u):v&7u;
            const unsigned a=(0x8000u+(w&0x3FFu)*16u+ty*2u)&0xFFFFu;
            if(vram[a]|vram[a+1u]){rows=y+1u;break;}
        }
    }
    for(unsigned y=0;y<rows;y++)
        memcpy(px+(size_t)y*pitch,px+(size_t)(2u*rows-1u-y)*pitch,SOM_CAM_W*bytes);
}
static inline void som_cam_box_draw(const uint8_t *ram,const uint8_t *vram,uint8_t *px,size_t pitch,
                                    int format,unsigned scale){
    const unsigned tm=0xB000u+((ram[0xE8]&1u)?0x800u:0u),bytes=format==1?4u:2u;
    for(unsigned y=7u;y<71u;y++)for(unsigned col=0;col<32u;col++){
        const unsigned v=y+1u,w=som_cam_u16(vram+tm+2u*((v>>3)*32u+col));
        if(!w)continue;
        const unsigned ty=(w&0x8000u)?7u-(v&7u):v&7u;
        const unsigned a=(0x8000u+(w&0x3FFu)*16u+ty*2u)&0xFFFFu;
        for(unsigned k=0;k<8u;k++){
            const unsigned b=(w&0x4000u)?k:7u-k;
            const unsigned ink=(unsigned)(vram[a]>>b&1u)|(unsigned)(vram[a+1u]>>b&1u)<<1;
            if(!ink)continue;
            const unsigned c=som_cam_u16(ram+0x600u+2u*((w>>10&7u)*4u+ink));
            const uint32_t red=c&31u,green=c>>5&31u,blue=c>>10&31u;
            const uint32_t out=format==1?red<<19|green<<11|blue<<3:
                format==2?red<<11|green<<6|blue:red<<10|green<<5|blue;
            for(unsigned dy=0;dy<scale;dy++)for(unsigned dx=0;dx<scale;dx++)
                memcpy(px+(size_t)(y*scale+dy)*pitch+((col*8u+k)*scale+dx)*bytes,&out,bytes);
        }
    }
}
/* Expand one native tile row into eight mask bytes. The lookup key is
 * the actual current VRAM row, so animated glyphs and DMA are safe. */
static inline uint64_t som_cam_mask_bits(unsigned bits,int flipped){
    static uint64_t lut[2][256];static int ready;
    if(!ready){
        for(unsigned f=0;f<2;f++)for(unsigned b=0;b<256;b++){
            uint8_t row[8];for(unsigned k=0;k<8;k++)row[k]=(uint8_t)((b>>(f?k:7u-k))&1u);
            memcpy(&lut[f][b],row,8);
        }
        ready=1;
    }
    return lut[!!flipped][bits&255u];
}
/* Save the BG3 pixels (and the HUD portraits) of a 256x224 picture.
 * BG3: 32x32 map at VRAM B000/B800 (7E:00E8 bit 0), 2bpp tiles at 8000,
 * vertical scroll 7E:0040, screen line y shows BG line y+1 (checked against
 * the rendered HUD: every pixel matches). */
static inline unsigned som_cam_save(SomCamera *c,const uint8_t *ram,const uint8_t *vram,const uint8_t *oam,
                                    const uint8_t *px,size_t pitch,unsigned bytes,
                                    unsigned scale,uint8_t *mask,SomCamPixel *out,unsigned cap,
                                    const uint8_t *depth,unsigned depth_pitch){
    const unsigned tm=0xB000u+((ram[0xE8]&1u)?0x800u:0u),scroll=som_cam_u16(ram+0x40);
    unsigned n=0;
    c->window=0;
    /* Our own text box is drawn later: BG3 then only holds the HUD, to be hidden as in play. */
    const int talk=(ram[0xD0]&0x80u)!=0&&!c->own_box;
    /* clear only the rows marked last time (a full 57 KB memset every frame
     * otherwise; perf 2026-11-27). The caller keeps one mask buffer. */
    static uint8_t marked[SOM_CAM_H];
    static const uint8_t *marked_for;
    if(marked_for!=mask){memset(mask,0,SOM_CAM_W*SOM_CAM_H);memset(marked,0,sizeof(marked));marked_for=mask;}
    for(unsigned y=0;y<SOM_CAM_H;y++)if(marked[y]){memset(mask+y*SOM_CAM_W,0,SOM_CAM_W);marked[y]=0;}
    for(unsigned y=0;y<SOM_CAM_H;y++){
        /* BG3 also holds leftovers the game does not show (rows 13-15, below the HUD): only
         * the window's place, or the HUD band and the spell banner, count. */
        if(talk?y>=80u:(y<150u&&(y>=40u||scroll))||y+scroll>=230u)continue;
        const unsigned v=(y+1u+scroll)&0xFFu;
        for(unsigned col=0;col<32u;col++){
            const unsigned w=som_cam_u16(vram+tm+2u*((v>>3)*32u+col));
            if(!w)continue;
            const unsigned ty=(w&0x8000u)?7u-(v&7u):v&7u;
            const unsigned a=(0x8000u+(w&0x3FFu)*16u+ty*2u)&0xFFFFu;
            const unsigned bits=vram[a]|vram[a+1u];
            if(bits&&!depth){
                const uint64_t expanded=som_cam_mask_bits(bits,(w&0x4000u)!=0);
                memcpy(mask+y*SOM_CAM_W+col*8u,&expanded,8);marked[y]=1;
            }else
            for(unsigned k=0;bits&&k<8u;k++)
                if(bits>>((w&0x4000u)?k:7u-k)&1u){
                    const unsigned x=col*8u+k;
                    /* In Mode 1, BG3 can only win at depths 3, 6 or 17.
                     * A tile in its map can be hidden by world pixels. */
                    const unsigned z=depth?depth[(size_t)y*depth_pitch+x]&31u:3u;
                    if(z==3u||z==6u||z==17u){mask[y*SOM_CAM_W+x]=1;marked[y]=1;}
                }
        }
        /* a window's rows are kept whole, with its 8 px margins */
        unsigned filled=0;
        if(talk)
            for(unsigned x=0;x<SOM_CAM_W;x++)filled+=mask[y*SOM_CAM_W+x];
        if(filled>=160u){memset(mask+y*SOM_CAM_W,1,SOM_CAM_W);c->window=y+1u;marked[y]=1;}
    }
    /* Keep masking native HUD OAM while a text window is open. Dialogue
     * glyphs are captured from BG3 above; skipping OAM here left the party
     * portraits and HUD icons visible specifically during prompts. */
    if(oam)for(unsigned i=0;i<128u;i++){
        const uint8_t *e=oam+4u*i;
        const unsigned tile=e[2]|(unsigned)(e[3]&1u)<<8;
        const unsigned hi=oam[0x200u+i/4u]>>(2u*(i%4u))&3u,size=(hi&2u)?32u:16u;   /* the game's sprite sizes */
        if(tile<SOM_CAM_HUD_OBJ_FIRST||tile>SOM_CAM_HUD_OBJ_LAST||
           e[1]<SOM_CAM_HUD_TOP||e[1]>=0xE0u||(hi&1u))continue;
        const unsigned z=4u*(1u+((e[3]>>4)&3u));
        for(unsigned y=e[1]+1u;y<e[1]+1u+size&&y<SOM_CAM_H;y++){
            for(unsigned x=e[0];x<e[0]+size&&x<SOM_CAM_W;x++){
                if(depth&&(depth[(size_t)y*depth_pitch+x]&31u)!=z)continue;
                mask[y*SOM_CAM_W+x]=1;marked[y]=1;
            }
        }
    }
    if(c->window){memset(mask,1,c->window*SOM_CAM_W);memset(marked,1,c->window);}   /* and what is above it */
    for(unsigned y=0;y<SOM_CAM_H;y++){
        const uint8_t *m=mask+y*SOM_CAM_W;
        if(!memchr(m,1,SOM_CAM_W))continue;
        /* Field HUD sprites and BG3 gauges occupy the bottom band. They are
         * removed by som_cam_rub(), then represented by the relocated party
         * HUD. While a native message is active, preserve only its verified
         * upper-screen window pixels in the game's original font. */
        if(talk?y>=80u:y>=SOM_CAM_HUD_UI_TOP)continue;
        for(unsigned x=0;x<SOM_CAM_W;x++)if(m[x]&&n<cap){
            const size_t source_at=(size_t)(y*scale)*pitch+(size_t)(x*scale)*bytes;
            out[n].at=(uint32_t)((y*SOM_CAM_W+x)*bytes);
            out[n].ink=som_cam_get(px,source_at,bytes);n++;
        }
    }
    return n;
}
/* A row through the column map: out[x]=in[cols[x]], n a multiple of 8. This
 * was 4 % of the Steam Link's processor in play (2026-12-26): with NEON,
 * eight pixels of a row are one table lookup, for any zoom of 1x and more. */
#if defined(__ARM_NEON) && !defined(SOM_CAM_NO_NEON)
#include <arm_neon.h>
#define SOM_CAM_NEON 1
#endif
typedef struct {const uint8_t *cols;unsigned n;int fast;uint8_t base[2u*SOM_CAM_W/8u],at[2u*SOM_CAM_W/8u][16];} SomCamRow;
static inline void som_cam_row_plan(SomCamRow *r,const uint8_t *cols,unsigned n){
    r->cols=cols;r->n=n;r->fast=0;
#ifdef SOM_CAM_NEON
    for(unsigned k=0;k<n/8u;k++){
        const uint8_t *c=cols+8u*k;const unsigned base=c[0]>SOM_CAM_W-8u?SOM_CAM_W-8u:c[0];
        r->base[k]=(uint8_t)base;
        for(unsigned x=0;x<8u;x++){
            if(c[x]<base||c[x]-base>7u)return;
            r->at[k][2u*x]=(uint8_t)(2u*(c[x]-base));r->at[k][2u*x+1u]=(uint8_t)(2u*(c[x]-base)+1u);
        }
    }
    r->fast=1;
#endif
}
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O2")))
#endif
static void som_cam_row16(const SomCamRow *r,const uint16_t *in,uint16_t *out){
    const unsigned n=r->n;
#ifdef SOM_CAM_NEON
    if(r->fast){
        for(unsigned k=0;k<n/8u;k++){
            const uint8x16_t s=vld1q_u8((const uint8_t*)(in+r->base[k]));
            const uint8x8x2_t t={{vget_low_u8(s),vget_high_u8(s)}};
            vst1_u8((uint8_t*)(out+8u*k),vtbl2_u8(t,vld1_u8(r->at[k])));
            vst1_u8((uint8_t*)(out+8u*k+4u),vtbl2_u8(t,vld1_u8(r->at[k]+8)));
        }
        return;
    }
#endif
    const uint8_t *cols=r->cols;
    for(unsigned x=0;x<n;x+=4u){
        const uint16_t a=in[cols[x]],b=in[cols[x+1u]],c=in[cols[x+2u]],d=in[cols[x+3u]];
        out[x]=a;out[x+1u]=b;out[x+2u]=c;out[x+3u]=d;
    }
}
/* Scale the picture about the view; at a settled 2x every game pixel is
 * exactly 2x2 and the view starts on a whole pixel (som_cam_frame). `copy` is scratch of the same layout. */
static inline void som_cam_scale(const SomCamera *c,uint8_t *px,uint8_t *copy,size_t pitch,
                                 unsigned bytes){
    const float zoom_y=c->zoom*SOM_CAM_54_Y_SCALE;
    const int32_t step_x=(int32_t)(65536.0f/c->zoom);
    const int32_t step_y=(int32_t)(65536.0f/zoom_y);
    int32_t sx=som_cam_start(c,c->cx,128.0f,1.0f);
    int32_t sy=som_cam_start_zoom(c,c->cy,112.0f,1.0f,zoom_y);
    uint8_t cols[SOM_CAM_W];
    for(unsigned x=0;x<SOM_CAM_W;x++,sx+=step_x){
        const int32_t col=sx>>16;
        cols[x]=(uint8_t)(col<0?0:col>255?255:col);
    }
    SomCamRow across;som_cam_row_plan(&across,cols,SOM_CAM_W);
    {   /* only the source rows the view reads (half the frame at 2x) */
        int r0=(int)(sy>>16),r1=(int)((sy+step_y*(int32_t)(SOM_CAM_H-1))>>16);
        if(r0<0)r0=0;
        if(r1>SOM_CAM_H-1)r1=SOM_CAM_H-1;
        if(r1>=r0)memcpy(copy+(size_t)r0*pitch,px+(size_t)r0*pitch,(size_t)(r1-r0+1)*pitch);
    }
    int last=-1;
    for(unsigned y=0;y<SOM_CAM_H;y++,sy+=step_y){
        int row=(int)(sy>>16);
        if(row<0)row=0;
        if(row>SOM_CAM_H-1)row=SOM_CAM_H-1;
        uint8_t *dst=px+(size_t)y*pitch;
        if(row==last){memcpy(dst,dst-pitch,SOM_CAM_W*bytes);continue;}
        last=row;
        if(bytes==2u){
            const uint16_t *a=(const uint16_t*)(const void*)(copy+(size_t)row*pitch);
            uint16_t *b=(uint16_t*)(void*)dst;
            som_cam_row16(&across,a,b);
        }else{
            const uint32_t *a=(const uint32_t*)(const void*)(copy+(size_t)row*pitch);
            uint32_t *b=(uint32_t*)(void*)dst;
            for(unsigned x=0;x<SOM_CAM_W;x++)b[x]=a[cols[x]];
        }
    }
}
static inline void som_cam_hd_axis(uint8_t *map,unsigned count,
                                  int32_t start,unsigned limit,unsigned divisor){
    const unsigned numerator=32768u*256u;
    const unsigned step=numerator/divisor,remainder=numerator%divisor;
    unsigned error=0;
    /* Carry the remainder to reproduce floor(index * numerator / divisor)
     * without wide division for every output column and row. */
    for(unsigned i=0;i<count;i++){
        const int32_t pixel=start>>16;
        map[i]=(uint8_t)(pixel<0?0:pixel>(int32_t)limit?limit:(unsigned)pixel);
        start+=(int32_t)step;
        error+=remainder;
        if(error>=divisor){error-=divisor;start++;}
    }
}
/* The same into a 512x448 picture: `out` has pitch 512*bytes. A small bias
 * keeps thirds from falling just short of their game pixel. */
static inline void som_cam_scale_hd(const SomCamera *c,const uint8_t *px,size_t pitch,
                                    uint8_t *out,unsigned bytes){
    const unsigned divisor_x=(unsigned)(c->zoom*256.0f);
    const unsigned divisor_y=(unsigned)(c->zoom*SOM_CAM_54_Y_SCALE*256.0f);
    uint8_t cols[2u*SOM_CAM_W],rows[2u*SOM_CAM_H];
    som_cam_hd_axis(cols,2u*SOM_CAM_W,som_cam_start(c,c->cx,128.0f,2.0f)+512,SOM_CAM_W-1u,divisor_x);
    som_cam_hd_axis(rows,2u*SOM_CAM_H,som_cam_start_zoom(c,c->cy,112.0f,2.0f,
        c->zoom*SOM_CAM_54_Y_SCALE)+512,SOM_CAM_H-1u,divisor_y);
    SomCamRow across;som_cam_row_plan(&across,cols,2u*SOM_CAM_W);
    int last=-1;
    const size_t line=2u*SOM_CAM_W*bytes;
    for(unsigned y=0;y<2u*SOM_CAM_H;y++){
        const int row=rows[y];
        uint8_t *dst=out+(size_t)y*line;
        if(row==last){memcpy(dst,dst-line,line);continue;}
        last=row;
        if(bytes==2u){
            const uint16_t *a=(const uint16_t*)(const void*)(px+(size_t)row*pitch);
            uint16_t *b=(uint16_t*)(void*)dst;
            som_cam_row16(&across,a,b);
        }else{
            const uint32_t *a=(const uint32_t*)(const void*)(px+(size_t)row*pitch);
            uint32_t *b=(uint32_t*)(void*)dst;
            for(unsigned x=0;x<2u*SOM_CAM_W;x++)b[x]=a[cols[x]];
        }
    }
}
/* Reduce an already doubled SNES surface to the indexed 256x224 source used
 * by som_cam_scale_hd. Sampling each native pixel's top-left keeps nearest
 * neighbor art crisp; the resulting 512x448 image is then rebuilt uniformly. */
static inline void som_cam_downsample_hd(const uint8_t *src,size_t src_pitch,
                                         uint8_t *dst,unsigned bytes){
    const size_t dst_pitch=(size_t)SOM_CAM_W*bytes;
    for(unsigned y=0;y<SOM_CAM_H;y++)
        for(unsigned x=0;x<SOM_CAM_W;x++)
            memcpy(dst+(size_t)y*dst_pitch+(size_t)x*bytes,
                   src+(size_t)(2u*y)*src_pitch+(size_t)(2u*x)*bytes,bytes);
}
static inline void som_cam_restore_hd(uint8_t *out,unsigned bytes,const SomCamPixel *in,unsigned n){
    /* The camera works on packed rows. Split each saved byte offset at the
     * power-of-two source pitch, then expand both coordinates. */
    const size_t pitch=SOM_CAM_W*bytes,line=2u*pitch;
    for(unsigned i=0;i<n;i++){
        const size_t at=in[i].at;
        uint8_t *d=out+2u*(at+(at&~(pitch-1u)));
        if(bytes==2u){
            const uint16_t pixel=(uint16_t)in[i].ink;
            const uint16_t pair[]={pixel,pixel};
            memcpy(d,pair,sizeof(pair));memcpy(d+line,pair,sizeof(pair));
        }else{
            const uint32_t pair[]={in[i].ink,in[i].ink};
            memcpy(d,pair,sizeof(pair));memcpy(d+line,pair,sizeof(pair));
        }
    }
}
/* Put the saved text back, exactly where the game drew it. */
static inline void som_cam_restore(uint8_t *px,unsigned bytes,const SomCamPixel *in,unsigned n){
    for(unsigned i=0;i<n;i++)memcpy(px+in[i].at,&in[i].ink,bytes);
}
/* Composite the extracted native UI as a sparse transparent layer. The camera
 * first restores it after scaling so the text stays at native size; the final
 * presentation pass calls this again after world effects so actors, weapons
 * and combat graphics cannot paint over HUD glyphs or dialogue pixels. */
static inline void som_cam_composite_ui(uint8_t *px,unsigned bytes,
                                        const SomCamPixel *ui,unsigned count,
                                        int doubled){
    if(!px||!ui||!count)return;
    if(doubled)som_cam_restore_hd(px,bytes,ui,count);
    else som_cam_restore(px,bytes,ui,count);
}
/* Before scaling: rub the text out of the world, or its scaled ghost shows
 * next to the real one. Each masked run takes the texture right beside
 * it; a row masked from edge to edge takes the row above.
 * (Copying from 48 rows up showed the scene twice: player, 2026-11-25.) */
static inline void som_cam_rub(const uint8_t *mask,uint8_t *px,size_t pitch,unsigned bytes){
    for(unsigned y=0;y<SOM_CAM_H;y++){
        const uint8_t *m=mask+y*SOM_CAM_W;
        if(!memchr(m,1,SOM_CAM_W))continue;
        uint8_t *row=px+(size_t)y*pitch;
        if(!memchr(m,0,SOM_CAM_W)){
            unsigned from=y;
            if(y)from=y-1u;                          /* already clean: rows go down */
            else while(from<SOM_CAM_H-1u&&!memchr(mask+from*SOM_CAM_W,0,SOM_CAM_W))from++;
            if(from!=y)memcpy(row,px+(size_t)from*pitch,SOM_CAM_W*bytes);
            continue;
        }
        for(unsigned x=0;x<SOM_CAM_W;){
            if(!m[x]){x++;continue;}
            unsigned end=x;
            while(end<SOM_CAM_W&&m[end])end++;
            for(unsigned k=x;k<end;k++){             /* the texture just left of it, already clean */
                unsigned from=end;
                if(2u*x>=k+1u&&x)from=2u*x-1u-k;
                else if(x)from=x-1u-(k-x)%x;
                memcpy(row+k*bytes,row+from*bytes,bytes);
            }
            x=end;
        }
    }
}
/* Apply the logical 256x224 HUD mask to a pre-scaled 512x448 output. Each
 * logical pixel owns a 2x2 block; copy a neighboring unmasked block so the
 * removed native HUD stays transparent over the scene. */
static inline void som_cam_rub_hd(const uint8_t *mask,uint8_t *px,size_t pitch,unsigned bytes){
    for(unsigned y=0;y<SOM_CAM_H;y++){
        const uint8_t *m=mask+y*SOM_CAM_W;
        if(!memchr(m,1,SOM_CAM_W))continue;
        if(!memchr(m,0,SOM_CAM_W)){
            unsigned from=y?y-1u:y+1u;
            if(!y)while(from<SOM_CAM_H&&!memchr(mask+from*SOM_CAM_W,0,SOM_CAM_W))from++;
            if(from<SOM_CAM_H){
                const size_t src=(size_t)(from*2u)*pitch;
                const size_t dst=(size_t)(y*2u)*pitch;
                memcpy(px+dst,px+src,pitch*2u);
            }
            continue;
        }
        unsigned x=0;
        while(x<SOM_CAM_W){
            if(!m[x]){x++;continue;}
            unsigned end=x;while(end<SOM_CAM_W&&m[end])end++;
            for(unsigned k=x;k<end;k++){
                unsigned from=end;
                if(2u*x>=k+1u&&x)from=2u*x-1u-k;
                else if(x)from=x-1u-(k-x)%x;
                const size_t src=(size_t)(y*2u)*pitch+(size_t)(from*2u)*bytes;
                const size_t dst=(size_t)(y*2u)*pitch+(size_t)(k*2u)*bytes;
                for(unsigned dy=0;dy<2u;dy++){
                    memcpy(px+dst+(size_t)dy*pitch,px+src+(size_t)dy*pitch,2u*bytes);
                }
            }
            x=end;
        }
    }
}
#endif
