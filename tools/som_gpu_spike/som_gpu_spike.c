/* GPU renderer feasibility spike for the Steam Link (docs: the plan in
 * memory/som-render-engine). A libretro core with no game that asks the
 * frontend for an OpenGL ES 2 context and draws an SNES Mode 1 picture the
 * way the new renderer would: three tile layers looked up per pixel in one
 * fragment shader (tilemap -> tile -> palette, per-line scroll), plus 128
 * sprites as quads, with the per-frame uploads a real frame needs (tile
 * changes, tilemaps, palette, line state, OAM).
 *
 * It answers two questions on the device:
 *   1. does RetroArch there give a core a GLES2 context (SET_HW_RENDER)?
 *   2. what does a frame cost: CPU time in retro_run (uploads + draw
 *      submission) and, with SPIKE_FINISH=1, GPU time (glFinish)?
 * Every 120 frames it logs "[gpu-spike] ..." to stderr.
 *
 * Build: see tools/som_gpu_spike/build.sh. Nothing here reads a ROM. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <GLES2/gl2.h>
#include "../../src/vendor/libretro.h"

static retro_environment_t env_cb;
static retro_video_refresh_t video_cb;
static struct retro_hw_render_callback hw;
static int gl_ready,finish_each;
static GLuint prog_bg,prog_obj,tex_tiles,tex_maps,tex_pal,tex_lines,vbo_quad,vbo_obj;
static GLint bg_pos,obj_pos,obj_uv,obj_pal,obj_depth;
static unsigned long frame;
static double cpu_sum,cpu_worst,gpu_sum,interval_sum,interval_worst;
static unsigned long n_sum;
static struct timespec last_frame;

#define W 256
#define H 224
/* tiles: 2048 8x8 tiles decoded to palette indexes, 128 per row */
#define TILE_TEX_W 1024
#define TILE_TEX_H 128
static uint8_t tiles[TILE_TEX_H][TILE_TEX_W];
static uint8_t maps[96][64][2];           /* 3 BG tilemaps, 64x32 entries */
static uint8_t pal[256][4];
static uint8_t lines[H][8][4];            /* per line: 3 BG scroll x/y (+ spare) */
static float obj_verts[128*6*6];          /* x,y,u,v,palette,depth per vertex */

static double now_ms(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (double)t.tv_sec*1e3+(double)t.tv_nsec/1e6;
}
static GLuint shader(GLenum kind,const char *src){
    GLuint s=glCreateShader(kind);
    glShaderSource(s,1,&src,NULL);glCompileShader(s);
    GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[2048];glGetShaderInfoLog(s,sizeof(log),NULL,log);fprintf(stderr,"[gpu-spike] shader error: %s\n",log);}
    return s;
}
static GLuint program(const char *vs,const char *fs){
    GLuint p=glCreateProgram();
    glAttachShader(p,shader(GL_VERTEX_SHADER,vs));
    glAttachShader(p,shader(GL_FRAGMENT_SHADER,fs));
    glLinkProgram(p);
    GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);
    if(!ok){char log[2048];glGetProgramInfoLog(p,sizeof(log),NULL,log);fprintf(stderr,"[gpu-spike] link error: %s\n",log);}
    return p;
}
static const char *vs_bg=
    "attribute vec2 pos;varying vec2 px;\n"
    "void main(){px=(pos*0.5+0.5)*vec2(256.0,224.0);gl_Position=vec4(pos,0.0,1.0);}\n";
/* One BG layer: scroll from the line texture, tilemap entry (16 bits in
 * luminance+alpha), tile index, pixel in the decoded tile, palette. GLES2
 * has no integer bit operations, so the fields come out with floor/mod. */
static const char *fs_bg=
    "precision highp float;varying vec2 px;\n"
    "uniform sampler2D tiles,maps,pal,lines;\n"
    "vec4 layer(float bg,float bpp4,out float prio){\n"
    "  float y=floor(224.0-px.y);\n"
    "  vec4 l=texture2D(lines,vec2((bg*2.0+0.5)/8.0,(y+0.5)/224.0));\n"
    "  vec2 scroll=vec2(l.r*255.0+l.g*255.0*256.0,l.b*255.0+l.a*255.0*256.0);\n"
    "  vec2 p=mod(floor(px.x)+vec2(scroll.x,0.0)+vec2(0.0,y+scroll.y),vec2(512.0,256.0));\n"
    "  vec2 cell=floor(p/8.0);\n"
    "  vec4 e=texture2D(maps,vec2((cell.x+0.5)/64.0,(bg*32.0+cell.y+0.5)/96.0));\n"
    "  float lo=floor(e.r*255.0+0.5),hi=floor(e.a*255.0+0.5);\n"
    "  float tile=lo+mod(hi,4.0)*256.0;\n"
    "  float palette=mod(floor(hi/4.0),8.0);prio=mod(floor(hi/32.0),2.0);\n"
    "  float hf=mod(floor(hi/64.0),2.0),vf=floor(hi/128.0);\n"
    "  vec2 in_tile=mod(p,8.0);\n"
    "  in_tile=mix(in_tile,7.0-in_tile,vec2(hf,vf));\n"
    "  vec2 t=vec2(mod(tile,128.0)*8.0+in_tile.x,floor(tile/128.0)*8.0+in_tile.y);\n"
    "  float index=floor(texture2D(tiles,(t+0.5)/vec2(1024.0,128.0)).r*255.0+0.5);\n"
    "  if(index<0.5)return vec4(0.0);\n"
    "  float colour=mix(palette*4.0,palette*16.0,bpp4)+index;\n"
    "  return vec4(texture2D(pal,vec2((colour+0.5)/256.0,0.5)).rgb,1.0);\n"
    "}\n"
    "void main(){\n"
    "  float p1,p2,p3;\n"
    "  vec4 b1=layer(0.0,1.0,p1),b2=layer(1.0,1.0,p2),b3=layer(2.0,0.0,p3);\n"
    "  vec4 c=texture2D(pal,vec2(0.5/256.0,0.5));\n"
    /* Mode 1 order (back to front, simplified): BG3 lo, BG2 lo, BG1 lo,
     * BG2 hi, BG1 hi, BG3 hi; sprites go in between through depth */
    "  float d=0.95;\n"
    "  if(b3.a>0.0&&p3<0.5){c=b3;d=0.9;}\n"
    "  if(b2.a>0.0&&p2<0.5){c=b2;d=0.8;}\n"
    "  if(b1.a>0.0&&p1<0.5){c=b1;d=0.7;}\n"
    "  if(b2.a>0.0&&p2>0.5){c=b2;d=0.5;}\n"
    "  if(b1.a>0.0&&p1>0.5){c=b1;d=0.4;}\n"
    "  if(b3.a>0.0&&p3>0.5){c=b3;d=0.1;}\n"
    "  gl_FragColor=vec4(c.rgb,1.0);gl_FragDepthEXT_unused: ;\n"
    "}\n";
static const char *vs_obj=
    "attribute vec2 pos;attribute vec2 uv;attribute float palette;attribute float depth;\n"
    "varying vec2 t;varying float pl;\n"
    "void main(){t=uv;pl=palette;gl_Position=vec4(pos.x/128.0-1.0,1.0-pos.y/112.0,depth*2.0-1.0,1.0);}\n";
static const char *fs_obj=
    "precision highp float;varying vec2 t;varying float pl;uniform sampler2D tiles,pal;\n"
    "void main(){\n"
    "  float index=floor(texture2D(tiles,(floor(t)+0.5)/vec2(1024.0,128.0)).r*255.0+0.5);\n"
    "  if(index<0.5)discard;\n"
    "  gl_FragColor=texture2D(pal,vec2((128.0+pl*16.0+index+0.5)/256.0,0.5));\n"
    "}\n";

static void fill_synthetic(unsigned f){
    /* tiles change a little each frame (the heroes' poses: 96 tiles) */
    for(unsigned i=0;i<96u;i++){
        const unsigned tile=(f*7u+i*13u)&2047u,tx=(tile&127u)*8u,ty=(tile>>7)*8u;
        for(unsigned y=0;y<8u;y++)for(unsigned x=0;x<8u;x++)tiles[ty+y][tx+x]=(uint8_t)((x^y^f^i)&15u);
    }
    for(unsigned m=0;m<96u;m++)for(unsigned x=0;x<64u;x++){
        const unsigned tile=(x*31u+m*17u+f/30u)&1023u;
        maps[m][x][0]=(uint8_t)tile;
        maps[m][x][1]=(uint8_t)((tile>>8)|(((x+m)&7u)<<2)|(((x^m)&1u)<<5)|((x&1u)<<6));
    }
    for(unsigned i=0;i<256u;i++){pal[i][0]=(uint8_t)(i*3u+f);pal[i][1]=(uint8_t)(i*5u);pal[i][2]=(uint8_t)(255u-i);pal[i][3]=255u;}
    for(unsigned y=0;y<H;y++)for(unsigned b=0;b<3u;b++){
        const unsigned sx=(f+b*40u+(b==2u?0u:y/32u))&511u,sy=(f/2u+b*20u)&255u;
        lines[y][b*2u][0]=(uint8_t)sx;lines[y][b*2u][1]=(uint8_t)(sx>>8);
        lines[y][b*2u][2]=(uint8_t)sy;lines[y][b*2u][3]=(uint8_t)(sy>>8);
    }
    float *v=obj_verts;
    for(unsigned s=0;s<128u;s++){
        const float x=(float)((s*37u+f)%240u),y=(float)((s*53u+f/2u)%208u);
        const float u=(float)((s&127u)*8u),vv=(float)(((s>>7)+8u)*8u);
        const float palette=(float)(s&7u),depth=(s&3u)==0u?0.85f:(s&3u)==1u?0.6f:0.3f;
        const float q[6][4]={{x,y,u,vv},{x+16,y,u+16,vv},{x,y+16,u,vv+16},{x+16,y,u+16,vv},{x+16,y+16,u+16,vv+16},{x,y+16,u,vv+16}};
        for(unsigned k=0;k<6u;k++){*v++=q[k][0];*v++=q[k][1];*v++=q[k][2];*v++=q[k][3];*v++=palette;*v++=depth;}
    }
}
static GLuint make_tex(GLenum format,int w,int h,const void *data){
    GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D,0,(GLint)format,w,h,0,format,GL_UNSIGNED_BYTE,data);
    return t;
}
static void context_reset(void){
    fprintf(stderr,"[gpu-spike] context ready: %s / %s / %s\n",(const char*)glGetString(GL_VENDOR),
            (const char*)glGetString(GL_RENDERER),(const char*)glGetString(GL_VERSION));
    prog_bg=program(vs_bg,fs_bg);prog_obj=program(vs_obj,fs_obj);
    bg_pos=glGetAttribLocation(prog_bg,"pos");
    obj_pos=glGetAttribLocation(prog_obj,"pos");obj_uv=glGetAttribLocation(prog_obj,"uv");
    obj_pal=glGetAttribLocation(prog_obj,"palette");obj_depth=glGetAttribLocation(prog_obj,"depth");
    fill_synthetic(0);
    tex_tiles=make_tex(GL_LUMINANCE,TILE_TEX_W,TILE_TEX_H,tiles);
    tex_maps=make_tex(GL_LUMINANCE_ALPHA,64,96,maps);
    tex_pal=make_tex(GL_RGBA,256,1,pal);
    tex_lines=make_tex(GL_RGBA,8,H,lines);
    static const float quad[]={-1,-1,1,-1,-1,1,1,1};
    glGenBuffers(1,&vbo_quad);glBindBuffer(GL_ARRAY_BUFFER,vbo_quad);
    glBufferData(GL_ARRAY_BUFFER,sizeof(quad),quad,GL_STATIC_DRAW);
    glGenBuffers(1,&vbo_obj);glBindBuffer(GL_ARRAY_BUFFER,vbo_obj);
    glBufferData(GL_ARRAY_BUFFER,sizeof(obj_verts),NULL,GL_STREAM_DRAW);
    gl_ready=1;
    const char *f=getenv("SPIKE_FINISH");finish_each=f&&!strcmp(f,"1");
}
static void context_destroy(void){gl_ready=0;}

void retro_set_environment(retro_environment_t cb){
    env_cb=cb;
    bool no_game=true;cb(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME,&no_game);
}
void retro_set_video_refresh(retro_video_refresh_t cb){video_cb=cb;}
void retro_set_audio_sample(retro_audio_sample_t cb){(void)cb;}
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb){(void)cb;}
void retro_set_input_poll(retro_input_poll_t cb){(void)cb;}
void retro_set_input_state(retro_input_state_t cb){(void)cb;}
unsigned retro_api_version(void){return RETRO_API_VERSION;}
void retro_init(void){}
void retro_deinit(void){}
void retro_get_system_info(struct retro_system_info *i){
    memset(i,0,sizeof(*i));i->library_name="FlXtR GPU spike";i->library_version="1";i->need_fullpath=false;
}
void retro_get_system_av_info(struct retro_system_av_info *i){
    memset(i,0,sizeof(*i));
    i->geometry.base_width=W;i->geometry.base_height=H;i->geometry.max_width=W;i->geometry.max_height=H;
    i->geometry.aspect_ratio=4.0f/3.0f;i->timing.fps=60.0;i->timing.sample_rate=32040.0;
}
void retro_set_controller_port_device(unsigned p,unsigned d){(void)p;(void)d;}
void retro_reset(void){}
bool retro_load_game(const struct retro_game_info *g){
    (void)g;
    enum retro_pixel_format fmt=RETRO_PIXEL_FORMAT_XRGB8888;env_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT,&fmt);
    memset(&hw,0,sizeof(hw));
    hw.context_type=RETRO_HW_CONTEXT_OPENGLES2;
    hw.context_reset=context_reset;hw.context_destroy=context_destroy;
    hw.depth=true;hw.bottom_left_origin=true;
    if(!env_cb(RETRO_ENVIRONMENT_SET_HW_RENDER,&hw)){
        fprintf(stderr,"[gpu-spike] FRONTEND REFUSED SET_HW_RENDER (GLES2)\n");
        return false;
    }
    fprintf(stderr,"[gpu-spike] SET_HW_RENDER GLES2 accepted\n");
    return true;
}
void retro_unload_game(void){}
unsigned retro_get_region(void){return RETRO_REGION_NTSC;}
bool retro_load_game_special(unsigned t,const struct retro_game_info *g,size_t n){(void)t;(void)g;(void)n;return false;}
size_t retro_serialize_size(void){return 0;}
bool retro_serialize(void *d,size_t s){(void)d;(void)s;return false;}
bool retro_unserialize(const void *d,size_t s){(void)d;(void)s;return false;}
void *retro_get_memory_data(unsigned id){(void)id;return NULL;}
size_t retro_get_memory_size(unsigned id){(void)id;return 0;}
void retro_cheat_reset(void){}
void retro_cheat_set(unsigned i,bool e,const char *c){(void)i;(void)e;(void)c;}

void retro_run(void){
    const double t_now=now_ms();
    if(last_frame.tv_sec){
        const double prev=(double)last_frame.tv_sec*1e3+(double)last_frame.tv_nsec/1e6,iv=t_now-prev;
        interval_sum+=iv;if(iv>interval_worst)interval_worst=iv;
    }
    clock_gettime(CLOCK_MONOTONIC,&last_frame);
    if(!gl_ready){video_cb(NULL,W,H,0);return;}
    fill_synthetic((unsigned)frame);                       /* stands in for the emulator's data */
    const double t0=now_ms();
    glBindFramebuffer(GL_FRAMEBUFFER,(GLuint)hw.get_current_framebuffer());
    glViewport(0,0,W,H);
    glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
    glClearDepthf(1.0f);glClear(GL_DEPTH_BUFFER_BIT);
    /* uploads: changed tiles (here all rows touched: worst case), maps, palette, lines */
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,tex_tiles);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,TILE_TEX_W,TILE_TEX_H,GL_LUMINANCE,GL_UNSIGNED_BYTE,tiles);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,tex_maps);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,64,96,GL_LUMINANCE_ALPHA,GL_UNSIGNED_BYTE,maps);
    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,tex_pal);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,256,1,GL_RGBA,GL_UNSIGNED_BYTE,pal);
    glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,tex_lines);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,8,H,GL_RGBA,GL_UNSIGNED_BYTE,lines);
    /* background layers: one full-screen pass, depth written per layer */
    glUseProgram(prog_bg);
    glUniform1i(glGetUniformLocation(prog_bg,"tiles"),0);glUniform1i(glGetUniformLocation(prog_bg,"maps"),1);
    glUniform1i(glGetUniformLocation(prog_bg,"pal"),2);glUniform1i(glGetUniformLocation(prog_bg,"lines"),3);
    glBindBuffer(GL_ARRAY_BUFFER,vbo_quad);
    glEnableVertexAttribArray((GLuint)bg_pos);glVertexAttribPointer((GLuint)bg_pos,2,GL_FLOAT,GL_FALSE,0,0);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    glDisableVertexAttribArray((GLuint)bg_pos);
    /* sprites: 128 quads */
    glUseProgram(prog_obj);
    glUniform1i(glGetUniformLocation(prog_obj,"tiles"),0);glUniform1i(glGetUniformLocation(prog_obj,"pal"),2);
    glBindBuffer(GL_ARRAY_BUFFER,vbo_obj);
    glBufferSubData(GL_ARRAY_BUFFER,0,sizeof(obj_verts),obj_verts);
    const GLsizei stride=6*sizeof(float);
    glEnableVertexAttribArray((GLuint)obj_pos);glVertexAttribPointer((GLuint)obj_pos,2,GL_FLOAT,GL_FALSE,stride,(void*)0);
    glEnableVertexAttribArray((GLuint)obj_uv);glVertexAttribPointer((GLuint)obj_uv,2,GL_FLOAT,GL_FALSE,stride,(void*)(2*sizeof(float)));
    glEnableVertexAttribArray((GLuint)obj_pal);glVertexAttribPointer((GLuint)obj_pal,1,GL_FLOAT,GL_FALSE,stride,(void*)(4*sizeof(float)));
    glEnableVertexAttribArray((GLuint)obj_depth);glVertexAttribPointer((GLuint)obj_depth,1,GL_FLOAT,GL_FALSE,stride,(void*)(5*sizeof(float)));
    glDrawArrays(GL_TRIANGLES,0,128*6);
    glDisableVertexAttribArray((GLuint)obj_pos);glDisableVertexAttribArray((GLuint)obj_uv);
    glDisableVertexAttribArray((GLuint)obj_pal);glDisableVertexAttribArray((GLuint)obj_depth);
    glUseProgram(0);glBindBuffer(GL_ARRAY_BUFFER,0);glDisable(GL_DEPTH_TEST);
    const double t1=now_ms();
    double gpu=0;
    if(finish_each){glFinish();gpu=now_ms()-t1;}
    video_cb(RETRO_HW_FRAME_BUFFER_VALID,W,H,0);
    const double cpu=t1-t0;
    cpu_sum+=cpu;gpu_sum+=gpu;if(cpu>cpu_worst)cpu_worst=cpu;n_sum++;
    if(++frame%120u==0u){
        fprintf(stderr,"[gpu-spike] frames %lu: CPU uploads+draw mean %.3f ms worst %.3f ms; GPU (glFinish) mean %.3f ms; "
                "frame interval mean %.2f ms worst %.2f ms\n",frame,cpu_sum/n_sum,cpu_worst,gpu_sum/n_sum,
                interval_sum/n_sum,interval_worst);
        cpu_sum=gpu_sum=cpu_worst=interval_sum=interval_worst=0;n_sum=0;
    }
}
