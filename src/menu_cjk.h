#ifndef FLXTR_MENU_CJK_H
#define FLXTR_MENU_CJK_H
/* The menu's pixel font is ASCII. Titles with Chinese, Japanese or Korean are
 * drawn with the karaoke font instead, when it is installed. */
#include "karaoke_lyrics.h"

static int menu_cjk(const char *line){
    for(const unsigned char *c=(const unsigned char*)line;*c;c++)
        if(*c>=0xe2&&*c<=0xed&&c[1]&&c[2]&&(*c!=0xe2||c[1]>=0xba))return 1;
    return 0;
}
/* Bytes of the first `limit` columns; a wide character takes two. */
static size_t menu_cjk_prefix(const char *line,int limit){
    size_t used=0;
    for(int columns=0;line[used];){
        unsigned char c=(unsigned char)line[used];
        size_t bytes=c<0x80?1:c<0xe0?2:c<0xf0?3:4;
        columns+=bytes>2?2:1;
        if(columns>limit)break;
        while(bytes--&&line[used])used++;
    }
    return used;
}
static int menu_cjk_draw(SDL_Renderer *target,int x,int y,const char *str,int scale,SDL_Color ink,int limit){
    static KaraokeLyrics font;
    static struct {char text[160];SDL_Surface *pixels;unsigned used;} cache[24];
    static unsigned clock;
    if(!menu_cjk(str)||!karaoke_lyrics_open(&font))return 0;
    char line[160];size_t bytes=menu_cjk_prefix(str,limit*5/4);
    if(bytes>=sizeof(line))bytes=menu_cjk_prefix(str,50);
    if(!bytes||bytes>=sizeof(line))return 0;
    memcpy(line,str,bytes);line[bytes]=0;
    int slot=0;
    for(int i=0;i<24;i++){
        if(cache[i].pixels&&!strcmp(cache[i].text,line)){slot=i;break;}
        if(cache[i].used<cache[slot].used)slot=i;
    }
    if(!cache[slot].pixels||strcmp(cache[slot].text,line)){
        SDL_FreeSurface(cache[slot].pixels);
        cache[slot].pixels=font.render(font.font,line,(SDL_Color){255,255,255,255});
        memcpy(cache[slot].text,line,bytes+1);
    }
    cache[slot].used=++clock;
    SDL_Surface *drawn=cache[slot].pixels;
    if(!drawn||drawn->h<1)return 0;
    const char *quality=SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY);
    char previous[16];snprintf(previous,sizeof(previous),"%s",quality?quality:"0");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    SDL_Texture *texture=SDL_CreateTextureFromSurface(target,drawn);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,previous);
    if(!texture)return 0;
    /* Small menu text is seven pixels high: too small for Hanzi. */
    int height=scale<2?15:scale*11,width=drawn->w*height/drawn->h,room=limit*6*scale;
    if(width>room){height=height*room/width;width=room;}
    SDL_Rect place={x,y+(7*scale-height)/2,width,height};
    SDL_SetTextureColorMod(texture,ink.r,ink.g,ink.b);
    SDL_RenderCopy(target,texture,NULL,&place);
    SDL_DestroyTexture(texture);
    return 1;
}
#endif
