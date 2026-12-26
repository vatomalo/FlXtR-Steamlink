#ifndef FLXTR_SOM_ONLINE_MENU_H
#define FLXTR_SOM_ONLINE_MENU_H
/* The pause menu's NET page: playing together (som_online_link.h). Pure. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define SON_LINES 16u
#define SON_LETTERS "ABCDEFGHJKLMNPRSTUVWXYZ"
enum { SON_R_HOST, SON_R_JOIN, SON_R_ROOM, SON_R_ENTER, SON_R_ADDRESS, SON_R_CODE, SON_R_SERVER, SON_R_TAIL, SON_ROWS };
enum { SON_P_NONE, SON_P_CLOSED, SON_P_HOST, SON_P_JOIN, SON_P_ROOM, SON_P_ENTER, SON_P_STOP, SON_P_TAIL, SON_P_SAVE };
typedef struct { int open;uint8_t row,edit,at;char address[16],server[22],code[7],note[33]; } SonMenu;   /* 100.069.007.081, the server's with :port */
static inline void son_menu_plain(const char *in,char *out,size_t size){  /* 010.000.000.035:43936 -> 10.0.0.35:43936 */
    unsigned a,b,c,d,p=0;
    const int n=sscanf(in,"%3u.%3u.%3u.%3u:%5u",&a,&b,&c,&d,&p);
    if(n==5)snprintf(out,size,"%u.%u.%u.%u:%u",a,b,c,d,p);
    else if(n==4)snprintf(out,size,"%u.%u.%u.%u",a,b,c,d);
    else snprintf(out,size,"%s","");
}
static inline int son_menu_wide(const char *in,char *out,size_t size,unsigned port){  /* the other way; port 0: none */
    unsigned a,b,c,d,p=port;
    if(sscanf(in,"%3u.%3u.%3u.%3u:%5u",&a,&b,&c,&d,&p)<4||a>255u||b>255u||c>255u||d>255u||p>65535u)return 0;
    if(port)snprintf(out,size,"%03u.%03u.%03u.%03u:%05u",a,b,c,d,p);else snprintf(out,size,"%03u.%03u.%03u.%03u",a,b,c,d);
    return 1;
}
/* The server a build of one's own fills in (scripts/build-som-core.sh reads
 * build/som-server.txt); empty in public builds. */
#ifndef SOM_DEFAULT_SERVER
#define SOM_DEFAULT_SERVER ""
#endif
static inline void son_menu_init(SonMenu *m){
    memset(m,0,sizeof(*m));memcpy(m->address,"192.168.001.001",16);memcpy(m->server,"000.000.000.000:43936",22);memcpy(m->code,"AAAAAA",7);
    (void)son_menu_wide(SOM_DEFAULT_SERVER,m->server,sizeof(m->server),43936u);
}
static inline int son_menu_read(SonMenu *m,const char *text){             /* som_online.txt */
    char v[32];const char *p;int n=0;
    if((p=strstr(text,"address="))&&sscanf(p+8,"%31s",v)==1)n+=son_menu_wide(v,m->address,sizeof(m->address),0);
    if((p=strstr(text,"server="))&&sscanf(p+7,"%31s",v)==1&&strncmp(v,"0.0.0.0",7))n+=son_menu_wide(v,m->server,sizeof(m->server),43936u);
    return n;
}
static inline char *son_menu_field(SonMenu *m){return m->row==SON_R_ADDRESS?m->address:m->row==SON_R_CODE?m->code:m->row==SON_R_SERVER?m->server:NULL;}
static inline int son_menu_press(SonMenu *m,uint16_t pressed,int busy){
#define SON_BTN(n) (pressed&(1u<<RETRO_DEVICE_ID_JOYPAD_##n))
    if(!pressed)return SON_P_NONE;
    m->note[0]=0;
    char *f=son_menu_field(m);
    if(m->edit&&f){
        const unsigned n=(unsigned)strlen(f);
        if(SON_BTN(A)||SON_BTN(B)){m->edit=0;return SON_P_SAVE;}
        if(SON_BTN(RIGHT)||SON_BTN(LEFT))do m->at=(uint8_t)((m->at+(SON_BTN(RIGHT)?1u:n-1u))%n);while(f[m->at]=='.'||f[m->at]==':');
        else if(SON_BTN(UP)||SON_BTN(DOWN)){
            const char *set=m->row==SON_R_CODE?SON_LETTERS:"0123456789",*c=strchr(set,f[m->at]);const unsigned k=(unsigned)strlen(set);
            f[m->at]=set[((c?(unsigned)(c-set):0u)+(SON_BTN(UP)?1u:k-1u))%k];
        }
        return SON_P_NONE;
    }
    m->edit=0;
    if(SON_BTN(A)){m->open=0;return SON_P_CLOSED;}
    if(busy)return SON_BTN(B)?SON_P_STOP:SON_P_NONE;
    if(SON_BTN(UP))m->row=(uint8_t)((m->row+SON_ROWS-1u)%SON_ROWS);
    else if(SON_BTN(DOWN))m->row=(uint8_t)((m->row+1u)%SON_ROWS);
    else if(SON_BTN(B)){
        if(son_menu_field(m)){m->edit=1;m->at=0;return SON_P_NONE;}
        return m->row==SON_R_HOST?SON_P_HOST:m->row==SON_R_JOIN?SON_P_JOIN:m->row==SON_R_ROOM?SON_P_ROOM:m->row==SON_R_ENTER?SON_P_ENTER:SON_P_TAIL;
    }
    return SON_P_NONE;
#undef SON_BTN
}
/* state: what goes on now, or "" when nothing does; tail: Tailscale's word. */
static inline int son_menu_line(const SonMenu *m,const char *state,const char *mine,const char *tail,unsigned line,char out[33]){
    static const char *const rows[SON_ROWS]={"Host: a friend calls me","Join: call the address","Host: through the server","Join: with the room code",
                                             "Address","Room","Server","Tailscale"};
    char wide[96];
    out[0]=0;
    if(line>=SON_LINES)return 0;
    if(!line)snprintf(wide,sizeof(wide),"%s",m->edit?"Up/Down:change  A:done":state[0]?"B:stop  A:close":"B:choose  A:close");
    else if(line==1u)snprintf(wide,sizeof(wide),"  Play together");
    else if(line<2u+SON_ROWS){
        const unsigned r=line-2u;const char c=r==m->row&&!state[0]?'>':' ';char plain[24];
        if(r==SON_R_ADDRESS||r==SON_R_SERVER||r==SON_R_CODE){
            const char *f=r==SON_R_ADDRESS?m->address:r==SON_R_SERVER?m->server:m->code;
            if(m->edit&&r==m->row)snprintf(wide,sizeof(wide),"%c%-8s%.*s[%c]%s",c,rows[r],(int)m->at,f,f[m->at],f+m->at+1);
            else{if(r==SON_R_CODE)snprintf(plain,sizeof(plain),"%s",f);else son_menu_plain(f,plain,sizeof(plain));
                 if(!strncmp(plain,"0.0.0.0",7))snprintf(plain,sizeof(plain),"not set");
                 snprintf(wide,sizeof(wide),"%c%-8s%s",c,rows[r],plain);}
        }else if(r==SON_R_TAIL)snprintf(wide,sizeof(wide),"%c%s",c,rows[r]);
        else snprintf(wide,sizeof(wide),"%c%s",c,rows[r]);
    }else if(line==10u)snprintf(wide,sizeof(wide),"  %s",tail);
    else if(line==12u)snprintf(wide,sizeof(wide),"  %s",m->note[0]?m->note:state);
    else if(line==13u)snprintf(wide,sizeof(wide),"%s%s",mine[0]?"  My address ":"",mine);
    else if(line==14u&&!state[0])snprintf(wide,sizeof(wide),"  The friend needs no save.");
    else return 1;
    memcpy(out,wide,32);out[32]=0;
    return 1;
}
#endif
