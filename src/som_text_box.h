#ifndef FLXTR_SOM_TEXT_BOX_H
#define FLXTR_SOM_TEXT_BOX_H
/* Our own blue text box (player, 2026-12-22: "dont capture it, stop it from
 * loading in code, intercept it and use our own blue textbox").
 *
 * The game's text engine runs untouched: it reads the script, types, pages,
 * waits for buttons, moves the choice cursor. What it never does any more is
 * put its box on the screen: the box is a tile map built at 7E:9C00 and
 * copied to BG3 by one routine ($C0:1C32). While we show the box, that
 * routine branches to the game's own clearing one ($C0:1C82, the same area
 * filled with zeroes) in the ROM image in memory. The HUD and the ring use
 * other copies. No pixel of the game's box is read.
 *
 * What the box says comes from the engine's own fields (som-decomp
 * docs/text.md, event-dialogue-*.md; traced on the Turbo ROM 2026-12-22):
 *   A170 state: 50 opening, 51 closing, 52 clear for a new page, 53/58 and
 *        54-57 typing, 5A choosing;   A162 window: 0 talk, 1 shop line, 2 money
 *   A165/A166 top/left tile, A16B/A16C inner height/width in tiles (while it
 *        opens A165-A168 are the edges so far)
 *   A17C/A17D tile row/column of the pen; A180 line
 *   A1A4 the line's 32 letters (5A = an option starts here, 5B = end)
 *   A1D4 number of options so far, A1D7+k their columns; A173 the chosen one's
 * The letter shapes are read from the player's ROM ($D2:DC00, 12 rows of 8).
 *
 * If a box is up that was not seen opening (a state loaded in the middle of
 * a talk), som_tb_native() says so and the caller lets the game show its
 * own box again. Pure: no I/O, no globals. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "som_overlay.h"

#define SOM_TB_UPLOAD 0x1C30u               /* file offset, headerless: F0 42 | A2 20 58 | AD 11 1D */
#define SOM_TB_CLEAR 0x1C82u
#define SOM_TB_FONT 0x12DC00u
#define SOM_TB_LINES 3u
#define SOM_TB_COLS 33u                      /* the engine's buffer */
#define SOM_TB_WIDE 48u                      /* a line may be typed in pieces */
#define SOM_TB_OPTIONS 8u
#define SOM_TB_SPACE 7                      /* px */

typedef struct {
    uint8_t text[SOM_TB_WIDE],option[SOM_TB_OPTIONS],options;
    uint8_t piece;                          /* where the piece in the engine's buffer starts */
    uint8_t shown;                          /* letters uncovered up to this tile column; 255 all */
} SomTbLine;
typedef struct {
    uint8_t open,top,left,bottom,right;     /* tiles, inclusive */
    uint8_t full[4];                        /* the same once it is all open */
    SomTbLine line[SOM_TB_LINES];
} SomTbWindow;
typedef struct {
    SomTbWindow win[2];                     /* 0 talk or shop line, 1 the money box over it */
    uint8_t state,event,choosing,choice,waiting,lost,bright;
    uint32_t frames;
} SomTextBox;

/* The upload as this build of the game has it: live (1), sent to the
 * clearing routine (2), or not the code we know (0). */
static inline int som_tb_upload_state(const uint8_t *rom,size_t size){
    static const uint8_t before[2]={0xF0u,0x42u},live[2]={0xA2u,0x20u},ours[2]={0x80u,SOM_TB_CLEAR-SOM_TB_UPLOAD-4u},
                         after[4]={0x58u,0xADu,0x11u,0x1Du},clear[5]={0xA9u,0x40u,0x1Cu,0x04u,0x1Du};
    if(!rom||size<SOM_TB_FONT+128u*12u)return 0;
    const uint8_t *b=rom+SOM_TB_UPLOAD;
    if(memcmp(b,before,2u)||memcmp(b+4,after,4u)||memcmp(rom+SOM_TB_CLEAR,clear,5u))return 0;
    return !memcmp(b+2,live,2u)?1:!memcmp(b+2,ours,2u)?2:0;
}
static inline int som_tb_upload_set(uint8_t *rom,size_t size,int on){
    const int is=som_tb_upload_state(rom,size);
    if(!is)return 0;
    if((is==1)!=(on!=0)){
        rom[SOM_TB_UPLOAD+2u]=on?0xA2u:0x80u;                               /* LDX #$5820 : BRA $1C82 */
        rom[SOM_TB_UPLOAD+3u]=on?0x20u:(uint8_t)(SOM_TB_CLEAR-SOM_TB_UPLOAD-4u);
    }
    return 1;
}
/* The field screen (1D05 is the BG mode: 1, a moment of 3 in some scenes; 5
 * and 7 are the status pages and the flight map, which keep their own way). */
static inline int som_tb_ours(const uint8_t *r){return r[0xE4]==1u&&r[0x1D05]!=5u&&r[0x1D05]!=7u;}
/* Text is up or about to be: an event, or a battle message (no event, the
 * same engine). Otherwise the upload stays the game's, for the ring. */
static inline int som_tb_busy(const uint8_t *r){return r[0xD0]!=0u||(r[0xA170]>=0x50u&&r[0xA170]<=0x5Au);}
static inline int som_tb_open(const SomTextBox *b){return b&&!b->lost&&(b->win[0].open||b->win[1].open);}
/* A box is up that we cannot show. */
static inline int som_tb_native(const SomTextBox *b){return b->lost;}
static inline void som_tb_reset(SomTextBox *b){memset(b,0,sizeof(*b));}

/* Once per picture, from the work RAM after it. */
static inline void som_tb_update(SomTextBox *b,const uint8_t *r){
    b->frames++;
    if(!som_tb_ours(r)||(b->event&&!r[0xD0]&&!r[0xA170])){som_tb_reset(b);return;}   /* an event's end takes all with it */
    b->event=r[0xD0]!=0u;
    const uint8_t st=r[0xA170],kind=r[0xA162],flags=r[0x1D04];
    const unsigned w=kind==2u?1u:0u;
    SomTbWindow *win=&b->win[w];
    b->bright=r[0xE6]&0x80u?0u:r[0xE6]&15u;
    b->waiting=(uint8_t)(r[0xD0]==0x83u||r[0xD0]==0x82u);
    b->choosing=(uint8_t)(st==0x5Au);
    if(b->choosing)b->choice=r[0xA173];
    const uint8_t top=r[0xA165],left=r[0xA166],bottom=r[0xA167],right=r[0xA168],tall=r[0xA16B],wide=r[0xA16C];
    if(st==0x50u&&flags){
        /* It grows from its middle. The first frame can still hold the last
         * window's edges at full size: wait for the small one. */
        const int whole=bottom-top==tall+1&&right-left==wide+1;
        if(b->state!=0x50u||!win->open){
            memset(win,0,sizeof(*win));b->lost=0;
            win->open=(uint8_t)!whole;
        }
        if(win->open){
            win->top=top;win->left=left;win->bottom=bottom;win->right=kind==1u?(uint8_t)(left+wide+1u):right;
            win->full[0]=(uint8_t)((top+bottom-tall-1)/2);win->full[2]=(uint8_t)(win->full[0]+tall+1u);
            win->full[1]=kind==1u?left:(uint8_t)((left+right-wide-1)/2);win->full[3]=(uint8_t)(win->full[1]+wide+1u);
        }
    }else if(st==0x51u&&flags){                      /* closing: the edges run back */
        if(win->open){win->top=top;win->left=left;win->bottom=bottom;win->right=right;}
    }else if(b->state==0x51u)win->open=0;
    for(unsigned i=0;i<2u;i++){
        SomTbWindow *o=&b->win[i];
        if(i==w&&(st==0x50u||st==0x51u))continue;
        o->top=o->full[0];o->left=o->full[1];o->bottom=o->full[2];o->right=o->full[3];
        if(i!=w)for(unsigned n=0;n<SOM_TB_LINES;n++)if(o->line[n].shown)o->line[n].shown=255u;
    }
    if(st==0x52u)memset(win->line,0,sizeof(win->line));
    if((st>=0x53u&&st<=0x57u)||st==0x58u){
        /* Answers on a line that began as plain text, "(Yes No)", are typed
         * as text: the marks in the line say what they are. */
        const int asks=st==0x58u||(r[0xA1D4]&&memchr(r+0xA1A4u,0x5A,SOM_TB_COLS));
        if(!win->open){b->lost=1;b->state=st;return;}
        /* The pen's row says which line is being typed; the line counter
         * steps a little later than the pen at a line's end. */
        const unsigned n=r[0xA180];
        const int row=(int)r[0xA17C]-(int)win->top-1;
        if(n<SOM_TB_LINES&&row>=0){
            SomTbLine *l=&win->line[n];
            const int typing=row==(int)(2u*n);
            unsigned letters=0;
            for(unsigned i=0;i<SOM_TB_COLS;i++)letters+=r[0xA1A4u+i]!=0u&&r[0xA1A4u+i]!=0x80u;
            if(typing&&!letters&&l->shown)l->shown=255u;             /* wiped for the next line: this one stands */
            else if(typing){
                if(!n&&r[0xA17D]<=win->left+1u)memset(win->line,0,sizeof(win->line));   /* a new page */
                /* "...matter. Have" and then " a": the next piece of the same
                 * line comes in the same buffer. A buffer that only grew is
                 * still the same piece. */
                unsigned had=0,len=0,same=0;
                for(unsigned i=l->piece;i<SOM_TB_WIDE;i++)if(l->text[i])had=i+1u-l->piece;
                for(unsigned i=0;i<SOM_TB_COLS;i++)if(r[0xA1A4u+i])len=i+1u;
                while(same<had&&same<len&&l->text[l->piece+same]==r[0xA1A4u+same])same++;
                if(had&&same<had&&same<2u){
                    l->piece=(uint8_t)(l->piece+had);
                    if(l->text[l->piece-1u]==0x80u&&r[0xA1A4]==0x80u)l->piece--;   /* one space is enough */
                }
                if(l->piece+len>SOM_TB_WIDE)len=l->piece<SOM_TB_WIDE?SOM_TB_WIDE-l->piece:0u;
                if(len){
                    memset(l->text+l->piece,0,SOM_TB_WIDE-l->piece);
                    memcpy(l->text+l->piece,r+0xA1A4u,len);
                }
                l->options=0;
                if(asks){
                    l->options=r[0xA1D4]>SOM_TB_OPTIONS?SOM_TB_OPTIONS:r[0xA1D4];
                    memcpy(l->option,r+0xA1D7u,l->options);
                }
                l->shown=r[0xA17D];
            }else if(l->text[0]||l->shown){
                l->shown=255u;
                if(asks){l->options=r[0xA1D4]>SOM_TB_OPTIONS?SOM_TB_OPTIONS:r[0xA1D4];
                              memcpy(l->option,r+0xA1D7u,l->options);}
            }
        }
    }else if(st!=0x50u&&st!=0x51u&&st!=0x52u)        /* typed out */
        for(unsigned i=0;i<SOM_TB_LINES;i++)if(win->line[i].shown)win->line[i].shown=255u;
    if(!b->win[0].open&&!b->win[1].open&&st==0x5Au)b->lost=1;
    b->state=st;
}

typedef struct {
    uint8_t *px;size_t pitch;int format;unsigned sx,sy;const uint8_t *font;unsigned bright;
} SomTbPen;
static inline uint32_t som_tb_ink(const SomTbPen *p,unsigned r,unsigned g,unsigned b){
    return som_overlay_color(p->format,r*p->bright/15u,g*p->bright/15u,b*p->bright/15u);
}
static inline void som_tb_bar(const SomTbPen *p,int x,int y,int w,int h,uint32_t ink){
    if(x<0){w+=x;x=0;}
    if(y<0){h+=y;y=0;}
    if(x+w>256)w=256-x;
    if(y+h>224)h=224-y;
    if(w>0&&h>0)som_overlay_fill(p->px,p->pitch,p->format,(unsigned)x*p->sx,(unsigned)y*p->sy,
                                 (unsigned)w*p->sx,(unsigned)h*p->sy,ink);
}
/* As the game sets them: the ink alone, 1 px between letters. */
static inline int som_tb_width(const uint8_t *font,uint8_t c,int *lead){
    const uint8_t *g=font+12u*(c&0x7Fu);unsigned all=0;
    int w=8,l=0;
    for(unsigned y=0;y<12u;y++)all|=g[y];
    if(!all){if(lead)*lead=0;return SOM_TB_SPACE;}
    while(!(all>>(w-1)&1u)){w--;l++;}
    while(!(all&1u)){all>>=1;w--;}
    if(lead)*lead=l;
    return w+1;
}
static inline int som_tb_letter(const SomTbPen *p,uint8_t c,int x,int y,uint32_t ink,uint32_t shade,int limit){
    const uint8_t *g=p->font+12u*(c&0x7Fu);
    int lead;const int w=som_tb_width(p->font,c,&lead);
    if(x+w-2>limit)return w;
    x-=lead;
    for(int pass=0;pass<2;pass++)
        for(int r=0;r<12;r++)for(int k=0;k<8;){
            if(!(g[r]>>(7-k)&1u)){k++;continue;}
            int e=k;while(e<8&&(g[r]>>(7-e)&1u))e++;
            som_tb_bar(p,x+k+(pass?0:1),y+r+(pass?0:1),e-k,1,pass?ink:shade);
            k=e;
        }
    return w;
}
static inline void som_tb_line_draw(const SomTbPen *p,const SomTextBox *b,const SomTbWindow *win,unsigned n,int money){
    const SomTbLine *l=&win->line[n];
    if(!l->shown)return;
    const int x0=(win->left+2)*8+2,y=(win->top+1+2*(int)n)*8+1,edge=(win->right+1)*8-7;
    const int limit=l->shown==255u?edge:l->shown*8+8<edge?l->shown*8+8:edge;
    const uint32_t white=som_tb_ink(p,248,248,255),shade=som_tb_ink(p,6,8,34),gold=som_tb_ink(p,255,214,96);
    unsigned end=0,option=0;int x=x0;
    for(unsigned i=0;i<SOM_TB_WIDE;i++)if(l->text[i]&&l->text[i]!=0x80u)end=i+1u;
    /* an amount at the end of a long gap stands at the right edge */
    unsigned tail=end;
    for(unsigned i=end,gap=0;i-->0u;){
        const uint8_t c=l->text[i];
        if(!c||c==0x80u){if(++gap>=2u&&(money||gap>=3u)){tail=i+gap;break;}}
        else gap=0;
    }
    if(money&&tail==end)tail=0;
    if(l->options)tail=end;
    int lit=0;
    for(unsigned i=0;i<end;i++){
        const uint8_t c=l->text[i];
        if(c==0x5Au){
            if(option<l->options){x=(l->option[option]+win->left+1)*8+2;lit=b->choosing&&l->option[option]==b->choice;}
            else return;                             /* not reached by the pen yet */
            option++;
            if(lit){                                 /* our cursor: a small gold arrow */
                const int bob=(int)(b->frames/8u&1u);
                for(int k=0;k<4;k++)som_tb_bar(p,x-7+bob+k,y+2+k,1,8-2*k,gold);
            }
            continue;
        }
        if(c==0x5Bu){lit=0;continue;}
        if(c==0x59u){const int tab=(win->left+20)*8;if(x<tab)x=tab;continue;}     /* the count in a shop line */
        if(c&&c<0x80u)continue;
        if(i==tail&&tail<end){
            int w=0;for(unsigned k=i;k<end;k++)w+=som_tb_width(p->font,l->text[k],NULL);
            if(edge-w>x)x=edge-w;
        }
        x+=som_tb_letter(p,c,x,y,lit?gold:white,shade,limit);
    }
}
static inline void som_tb_frame(const SomTbPen *p,int x,int y,int w,int h){
    const uint32_t dark=som_tb_ink(p,16,10,30),gold=som_tb_ink(p,232,178,74),pale=som_tb_ink(p,255,232,160);
    if(w<10||h<8)return;
    som_tb_bar(p,x+2,y,w-4,3,dark);som_tb_bar(p,x+2,y+h-3,w-4,3,dark);       /* the rim only: the blue covers the rest */
    som_tb_bar(p,x,y+2,3,h-4,dark);som_tb_bar(p,x+w-3,y+2,3,h-4,dark);
    som_tb_bar(p,x+1,y+1,1,1,dark);som_tb_bar(p,x+w-2,y+1,1,1,dark);
    som_tb_bar(p,x+1,y+h-2,1,1,dark);som_tb_bar(p,x+w-2,y+h-2,1,1,dark);
    som_tb_bar(p,x+3,y+1,w-6,1,pale);som_tb_bar(p,x+3,y+h-2,w-6,1,gold);
    som_tb_bar(p,x+1,y+3,1,h-6,pale);som_tb_bar(p,x+w-2,y+3,1,h-6,gold);
    som_tb_bar(p,x+2,y+2,1,1,pale);som_tb_bar(p,x+w-3,y+2,1,1,pale);
    som_tb_bar(p,x+2,y+h-3,1,1,gold);som_tb_bar(p,x+w-3,y+h-3,1,1,gold);
    /* the blue: lighter at the top, eight steps */
    for(int k=0;k<8;k++){
        const int a=y+3+(h-6)*k/8,e=y+3+(h-6)*(k+1)/8;
        som_tb_bar(p,x+3,a,w-6,e-a,som_tb_ink(p,24u-(unsigned)k*2u,40u-(unsigned)k*3u,140u-(unsigned)k*9u));
    }
    som_tb_bar(p,x+4,y+3,w-8,1,som_tb_ink(p,70,92,196));      /* a glint under the top edge */
}
/* On top of the finished picture; width x height any whole multiple of 256x224. */
static inline void som_tb_draw(const SomTextBox *b,const uint8_t *rom,size_t size,uint8_t *px,
                               unsigned width,unsigned height,size_t pitch,int format){
    const unsigned sx=width/256u,sy=height/224u;
    if(!som_tb_open(b)||!px||!rom||size<SOM_TB_FONT+128u*12u||!sx||!sy||width!=sx*256u||height!=sy*224u)return;
    const SomTbPen p={px,pitch,format,sx,sy,rom+SOM_TB_FONT,b->bright};
    for(unsigned w=0;w<2u;w++){
        const SomTbWindow *win=&b->win[w];
        if(!win->open||win->right<=win->left||win->bottom<=win->top||win->right>31u||win->bottom>27u)continue;
        const int x=win->left*8,y=win->top*8+2,ww=(win->right-win->left+1)*8,h=(win->bottom-win->top+1)*8-4;
        som_tb_frame(&p,x,y,ww,h);
        if(win->top!=win->full[0]||win->bottom!=win->full[2]||win->left!=win->full[1]||win->right!=win->full[3])continue;   /* moving */
        for(unsigned n=0;n<SOM_TB_LINES;n++)
            if((win->top+2+2*(int)n)<win->bottom)som_tb_line_draw(&p,b,win,n,w==1u);
        if(!w&&b->waiting&&(b->frames/16u&1u)&&win->bottom-win->top>4)   /* press a button */
            for(int k=0;k<4;k++)som_tb_bar(&p,x+ww-15+k,y+h-9+k,7-2*k,1,som_tb_ink(&p,255,214,96));
    }
}
#endif
