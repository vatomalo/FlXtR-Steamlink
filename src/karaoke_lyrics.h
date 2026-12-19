#ifndef FLXTR_KARAOKE_LYRICS_H
#define FLXTR_KARAOKE_LYRICS_H
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "karaoke_guide.h"

#define KARAOKE_LYRIC_PANEL_COLOR 0xe0142852u

/* Keep the regular player independent of SDL_ttf. The optional UltraStar
 * runtime supplies a font with Simplified and Traditional Chinese glyphs. */
typedef struct _TTF_Font KaraokeFont;
typedef struct {
    SDL_Surface *pixels;
    char text[KARAOKE_CUE_TEXT];
    int width,height;
} KaraokeLyricLine;
typedef struct {
    void *library;
    KaraokeFont *font;
    int tried;
    void (*quit)(void);
    void (*close)(KaraokeFont *);
    SDL_Surface *(*render)(KaraokeFont *, const char *, SDL_Color);
    KaraokeLyricLine lines[3];      /* lyric, pinyin, title */
} KaraokeLyrics;

static inline int karaoke_lyrics_unicode(const char *line){
    for(const unsigned char *c=(const unsigned char *)line;*c;c++)if(*c>=0x80)return 1;
    return 0;
}

static inline int karaoke_lyrics_open(KaraokeLyrics *lyrics){
    if(lyrics->tried)return lyrics->font!=NULL;
    lyrics->tried=1;
    lyrics->library=SDL_LoadObject("libSDL2_ttf-2.0.so.0");
    if(!lyrics->library){fprintf(stderr,"Karaoke lyric renderer unavailable: %s\n",SDL_GetError());return 0;}
    int (*init)(void)=(int (*)(void))SDL_LoadFunction(lyrics->library,"TTF_Init");
    KaraokeFont *(*open)(const char *,int)=(KaraokeFont *(*)(const char *,int))SDL_LoadFunction(lyrics->library,"TTF_OpenFont");
    lyrics->quit=(void (*)(void))SDL_LoadFunction(lyrics->library,"TTF_Quit");
    lyrics->close=(void (*)(KaraokeFont *))SDL_LoadFunction(lyrics->library,"TTF_CloseFont");
    lyrics->render=(SDL_Surface *(*)(KaraokeFont *,const char *,SDL_Color))SDL_LoadFunction(lyrics->library,"TTF_RenderUTF8_Blended");
    if(!init||!open||!lyrics->quit||!lyrics->close||!lyrics->render||init()<0)goto fail;
    lyrics->font=open("assets/karaoke-cjk.ttf",28);
    if(!lyrics->font)lyrics->font=open("ultrastardx/fonts/NotoSans/GoNotoCurrent-Regular.ttf",28);
    if(lyrics->font)return 1;
    lyrics->quit();
fail:
    fprintf(stderr,"Karaoke lyric font unavailable: %s\n",SDL_GetError());
    SDL_UnloadObject(lyrics->library);
    lyrics->library=NULL;
    return 0;
}

static inline SDL_Surface *karaoke_lyrics_fit(SDL_Surface *line,int width,int height){
    if(!line||(line->w<=width&&line->h<=height))return line;
    if(line->w*height>line->h*width)height=line->h*width/line->w;
    else width=line->w*height/line->h;
    SDL_Surface *fitted=SDL_CreateRGBSurface(0,width,height,32,0x00ff0000,0x0000ff00,0x000000ff,0xff000000);
    if(fitted){
        SDL_SetSurfaceBlendMode(line,SDL_BLENDMODE_NONE);
        if(SDL_BlitScaled(line,NULL,fitted,NULL)<0){SDL_FreeSurface(fitted);fitted=NULL;}
    }
    SDL_FreeSurface(line);
    return fitted;
}

static inline SDL_Surface *karaoke_lyrics_line(KaraokeLyrics *lyrics,int slot,const char *line,int width,int height){
    if(!karaoke_lyrics_open(lyrics))return NULL;
    KaraokeLyricLine *cached=&lyrics->lines[slot];
    if(cached->width==width&&cached->height==height&&!strcmp(cached->text,line))return cached->pixels;
    SDL_FreeSurface(cached->pixels);
    snprintf(cached->text,sizeof(cached->text),"%s",line);
    cached->width=width;cached->height=height;
    SDL_Surface *drawn=lyrics->render(lyrics->font,line,(SDL_Color){255,255,255,255});
    SDL_Surface *converted=drawn?SDL_ConvertSurfaceFormat(drawn,SDL_PIXELFORMAT_ARGB8888,0):NULL;
    SDL_FreeSurface(drawn);
    cached->pixels=karaoke_lyrics_fit(converted,width,height);
    return cached->pixels;
}

static inline void karaoke_lyrics_draw(const SDL_Surface *line,uint32_t *pixels,int stride,int width,int height){
    if(!line)return;
    int left=line->w<width?(width-line->w)/2:0;
    int top=line->h<height?(height-line->h)/2:0;
    for(int y=0;y<line->h&&y+top<height;y++){
        const uint32_t *glyph=(const uint32_t *)((const char *)line->pixels+y*line->pitch);
        uint32_t *row=pixels+(y+top)*stride+left;
        for(int x=0;x<line->w&&x+left<width;x++){
            unsigned alpha=glyph[x]>>24;
            if(!alpha)continue;
            /* Blend antialiasing into the lyric panel color. */
            unsigned background=255-alpha;
            const uint32_t panel=KARAOKE_LYRIC_PANEL_COLOR;
            row[x]=((alpha+(panel>>24)*background/255)<<24)|
                   ((alpha+(panel>>16&255)*background/255)<<16)|
                   ((alpha+(panel>>8&255)*background/255)<<8)|(alpha+(panel&255)*background/255);
        }
    }
}

/* A title the pixel font cannot show. Returns 0 when it can, or without a font. */
static inline int karaoke_lyrics_title(KaraokeLyrics *lyrics,uint32_t *pixels,int pitch,int x,int y,int width,const char *title){
    int wide=0;
    for(const unsigned char *c=(const unsigned char *)title;*c;c++)if(*c>=0xe3&&*c<=0xed)wide=1;
    SDL_Surface *line=wide?karaoke_lyrics_line(lyrics,2,title,width,24):NULL;
    if(!line)return 0;
    int stride=pitch/(int)sizeof(*pixels);
    karaoke_lyrics_draw(line,pixels+(y-5)*stride+x,stride,line->w,24);
    return 1;
}

static inline void karaoke_lyrics_free(KaraokeLyrics *lyrics){
    for(size_t i=0;i<sizeof(lyrics->lines)/sizeof(lyrics->lines[0]);i++)SDL_FreeSurface(lyrics->lines[i].pixels);
    if(lyrics->font){lyrics->close(lyrics->font);lyrics->quit();}
    if(lyrics->library)SDL_UnloadObject(lyrics->library);
}
#endif
