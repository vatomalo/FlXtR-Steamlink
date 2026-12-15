#ifndef FLXTR_KARAOKE_LYRICS_H
#define FLXTR_KARAOKE_LYRICS_H
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KARAOKE_LYRIC_PANEL_COLOR 0xe0142852u

/* Keep the regular player independent of SDL_ttf. The optional UltraStar
 * runtime supplies a font with Simplified and Traditional Chinese glyphs. */
typedef struct _TTF_Font KaraokeFont;
typedef struct {
    void *library;
    KaraokeFont *font;
    int tried;
    void (*quit)(void);
    void (*close)(KaraokeFont *);
    SDL_Surface *(*render)(KaraokeFont *, const char *, SDL_Color);
    SDL_Surface *line;
    char text[81];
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

static inline SDL_Surface *karaoke_lyrics_line(KaraokeLyrics *lyrics,const char *line){
    if(!karaoke_lyrics_open(lyrics))return NULL;
    if(!strcmp(lyrics->text,line))return lyrics->line;
    SDL_FreeSurface(lyrics->line);
    snprintf(lyrics->text,sizeof(lyrics->text),"%.80s",line);
    SDL_Surface *drawn=lyrics->render(lyrics->font,line,(SDL_Color){255,255,255,255});
    lyrics->line=drawn?SDL_ConvertSurfaceFormat(drawn,SDL_PIXELFORMAT_ARGB8888,0):NULL;
    SDL_FreeSurface(drawn);
    return lyrics->line;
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

static inline void karaoke_lyrics_free(KaraokeLyrics *lyrics){
    SDL_FreeSurface(lyrics->line);
    if(lyrics->font){lyrics->close(lyrics->font);lyrics->quit();}
    if(lyrics->library)SDL_UnloadObject(lyrics->library);
}
#endif
