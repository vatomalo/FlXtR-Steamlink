#ifndef FLXTR_SOM_ONLINE_LINK_H
#define FLXTR_SOM_ONLINE_LINK_H
/* Playing together: one TCP connection between two machines, never waiting.
 *
 *   direct  the guest calls the host's address (home network or Tailscale)
 *   server  both call a relay (tools/som_relay.py) and meet by a room code
 *
 * FlXtR's own Tailscale (Steam Link) lives in user space: calls out go through
 * its SOCKS door, 127.0.0.1:43928, and calls in arrive from 127.0.0.1.
 * Messages: kind, three bytes of length, content. One guest at a time. */
#include "platform_net.h"
#ifdef _WIN32                              /* words of the Windows headers that are names here */
#undef near
#undef far
#undef small
#undef ERROR
#undef OPAQUE
#undef TRANSPARENT
#undef IN
#undef OUT
#endif
#ifndef _WIN32
#include <netdb.h>
#include <poll.h>
#include <netinet/tcp.h>
#endif
#define SON_PORT 43935u
#define SON_RELAY_PORT 43936u
#define SON_SOCKS_PORT 43928u
#define SON_HELLO "FLXTR-MANA 1\n"
#define SON_OUT (1024u*1024u)
#define SON_IN (640u*1024u)
#define SON_SILENCE_MS 8000u
enum { SON_OFF, SON_WAITING, SON_CALLING, SON_SOCKS1, SON_SOCKS2, SON_ROOM, SON_GREET, SON_ON, SON_FAILED };
enum { SON_M_HELLO=1, SON_M_VIDEO, SON_M_SOUND, SON_M_PAD, SON_M_BYE, SON_M_ALIVE };
typedef struct {
    FlxtrSocket door,line;uint8_t stage,host,relay,socks,net;
    uint32_t ip;uint16_t port;char room[8],why[40];
    uint8_t *out,*in;size_t out_at,out_n,in_n;uint64_t since,heard,said,sent,got;
} SonLink;
/* Whom may a host let in without a room code? The tailnet, this machine, the home network. */
static inline int son_near(uint32_t ip){return (ip&0xFFC00000u)==0x64400000u||(ip>>24)==127u||flxtr_private_ipv4(ip);}
static inline int son_tailnet(uint32_t ip){return (ip&0xFFC00000u)==0x64400000u;}
static inline void son_drop_line(SonLink *l){
    if(flxtr_socket_valid(l->line))flxtr_socket_close(l->line);
    l->line=FLXTR_INVALID_SOCKET;l->out_at=l->out_n=l->in_n=0;
}
static inline void son_close(SonLink *l){
    if(l->net){
        son_drop_line(l);if(flxtr_socket_valid(l->door))flxtr_socket_close(l->door);
        flxtr_network_stop();free(l->out);free(l->in);
    }
    memset(l,0,sizeof(*l));l->door=l->line=FLXTR_INVALID_SOCKET;
}
static inline void son_fail(SonLink *l,const char *why){
    char keep[40];snprintf(keep,sizeof(keep),"%s",why);
    const uint8_t host=l->host;son_close(l);l->stage=SON_FAILED;l->host=host;memcpy(l->why,keep,sizeof(keep));
}
static inline int son_begin(SonLink *l,int host,uint64_t now){
    son_close(l);
    if(flxtr_network_start()){l->stage=SON_FAILED;snprintf(l->why,sizeof(l->why),"No network");return 0;}
    l->net=1;l->host=(uint8_t)host;l->since=l->heard=l->said=now;
    l->out=malloc(SON_OUT);l->in=malloc(SON_IN);
    if(!l->out||!l->in){son_fail(l,"No memory");return 0;}
    return 1;
}
static inline int son_listen(SonLink *l,uint16_t port,uint64_t now){
    if(!son_begin(l,1,now))return 0;
    struct sockaddr_in a;memset(&a,0,sizeof(a));a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(INADDR_ANY);
    l->door=socket(AF_INET,SOCK_STREAM,0);
#ifndef _WIN32
    {int one=1;if(flxtr_socket_valid(l->door))(void)setsockopt(l->door,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one));}
#endif
    if(!flxtr_socket_valid(l->door)||flxtr_socket_flags(l->door)||bind(l->door,(struct sockaddr*)&a,sizeof(a))||listen(l->door,2)){
        son_fail(l,"The port is taken");return 0;
    }
    l->stage=SON_WAITING;return 1;
}
static inline int son_dial(SonLink *l,uint32_t ip,uint16_t port){
    struct sockaddr_in a;memset(&a,0,sizeof(a));a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(ip);
    l->line=socket(AF_INET,SOCK_STREAM,0);
    if(!flxtr_socket_valid(l->line)||flxtr_socket_flags(l->line)){son_fail(l,"No network");return 0;}
    {int one=1;(void)setsockopt(l->line,IPPROTO_TCP,TCP_NODELAY,(const char*)&one,sizeof(one));}
    if(connect(l->line,(struct sockaddr*)&a,sizeof(a))){
        flxtr_socket_error();
        if(errno!=EINPROGRESS&&errno!=EAGAIN&&errno!=EWOULDBLOCK){son_fail(l,"Nobody there");return 0;}
    }
    l->stage=SON_CALLING;return 1;
}
/* room NULL: straight to a host. Else to a relay: "" asks for a room, a code enters one. */
static inline int son_call(SonLink *l,uint32_t ip,uint16_t port,const char *room,int host,int socks,uint64_t now){
    if(!son_begin(l,host,now))return 0;
    l->ip=ip;l->port=port;l->relay=room!=NULL;l->socks=(uint8_t)socks;
    if(room)snprintf(l->room,sizeof(l->room),"%s",room);
    return socks?son_dial(l,0x7F000001u,SON_SOCKS_PORT):son_dial(l,ip,port);
}
static inline int son_put(SonLink *l,const void *bytes,size_t n){
    if(l->out_at&&(l->out_at==l->out_n||l->out_n+n>SON_OUT)){memmove(l->out,l->out+l->out_at,l->out_n-l->out_at);l->out_n-=l->out_at;l->out_at=0;}
    if(l->out_n+n>SON_OUT)return 0;
    memcpy(l->out+l->out_n,bytes,n);l->out_n+=n;return 1;
}
static inline size_t son_waiting(const SonLink *l){return l->out_n-l->out_at;}
/* A whole message or none of it. */
static inline int son_say(SonLink *l,unsigned kind,const void *bytes,size_t n,uint64_t now){
    const uint8_t head[4]={(uint8_t)kind,(uint8_t)n,(uint8_t)(n>>8),(uint8_t)(n>>16)};
    if(l->stage!=SON_ON||son_waiting(l)+n+4u>SON_OUT||!son_put(l,head,4)||(n&&!son_put(l,bytes,n)))return 0;
    l->said=now;return 1;
}
static inline void son_eat(SonLink *l,size_t n){memmove(l->in,l->in+n,l->in_n-n);l->in_n-=n;}
static inline int son_connected(const SonLink *l){
    int err=0;FlxtrSocklen size=sizeof(err);
#ifdef _WIN32
    fd_set w,e;struct timeval none={0,0};
    FD_ZERO(&w);FD_ZERO(&e);FD_SET(l->line,&w);FD_SET(l->line,&e);
    if(select(0,NULL,&w,&e,&none)<=0)return 0;
    if(FD_ISSET(l->line,&e))return -1;
#else
    struct pollfd p={l->line,POLLOUT,0};
    if(poll(&p,1,0)<=0)return 0;
#endif
    if(getsockopt(l->line,SOL_SOCKET,SO_ERROR,(char*)&err,&size)||err)return -1;
    return 1;
}
static inline void son_greet(SonLink *l){(void)son_put(l,SON_HELLO,sizeof(SON_HELLO)-1u);l->stage=SON_GREET;}
static inline void son_arrived(SonLink *l){
    if(!l->relay){son_greet(l);return;}
    char line[48];
    if(l->host)snprintf(line,sizeof(line),"FLXTR-RELAY1 HOST\n");else snprintf(line,sizeof(line),"FLXTR-RELAY1 JOIN %s\n",l->room);
    (void)son_put(l,line,strlen(line));l->stage=SON_ROOM;
}
/* The line broke: a host at its own door waits for the next guest. */
static inline void son_lost(SonLink *l,const char *why,uint64_t now){
    if(l->host&&!l->relay){son_drop_line(l);l->stage=SON_WAITING;l->since=now;snprintf(l->why,sizeof(l->why),"%s",why);}
    else son_fail(l,why);
}
static inline void son_bye(SonLink *l){
    const uint8_t bye[4]={SON_M_BYE,0,0,0};
    if(l->stage==SON_ON&&!son_waiting(l))(void)flxtr_socket_send(l->line,bye,4);
    son_close(l);
}
/* Once a frame: calls, sends and reads what goes without waiting. */
static inline void son_tick(SonLink *l,uint64_t now){
    if(l->stage==SON_WAITING){
        struct sockaddr_in a;FlxtrSocklen size=sizeof(a);
        const FlxtrSocket s=accept(l->door,(struct sockaddr*)&a,&size);
        if(!flxtr_socket_valid(s))return;
        if(!son_near(ntohl(a.sin_addr.s_addr))||flxtr_socket_flags(s)){flxtr_socket_close(s);return;}
        {int one=1;(void)setsockopt(s,IPPROTO_TCP,TCP_NODELAY,(const char*)&one,sizeof(one));}
        l->line=s;l->ip=ntohl(a.sin_addr.s_addr);l->since=l->heard=now;son_greet(l);
    }
    if(l->stage==SON_CALLING){
        const int r=son_connected(l);
        if(r<0||(!r&&now-l->since>10000u)){son_fail(l,l->socks?"Tailscale is not running":l->relay?"The server does not answer":"Nobody there");return;}
        if(!r)return;
        l->heard=now;
        if(l->socks){(void)son_put(l,"\5\1\0",3);l->stage=SON_SOCKS1;}else son_arrived(l);
    }
    if(l->stage<SON_SOCKS1||l->stage>SON_ON)return;
    while(son_waiting(l)){
        const ptrdiff_t n=flxtr_socket_send(l->line,l->out+l->out_at,son_waiting(l));
        if(n>0){l->out_at+=(size_t)n;l->sent+=(uint64_t)n;continue;}
        if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))break;
        son_lost(l,errno==ECONNRESET||errno==EPIPE?"The other one left":"The line broke",now);return;
    }
    while(l->in_n<SON_IN){
        const ptrdiff_t n=flxtr_socket_recv(l->line,l->in+l->in_n,SON_IN-l->in_n);
        if(n>0){l->in_n+=(size_t)n;l->got+=(uint64_t)n;l->heard=now;continue;}
        if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))break;
        if(l->in_n&&l->stage==SON_ROOM)break;                  /* the server's last word first */
        son_lost(l,l->stage==SON_SOCKS2?"Nobody there":"The other one left",now);return;
    }
    if(l->stage==SON_SOCKS1&&l->in_n>=2u){
        if(l->in[0]!=5u||l->in[1]){son_fail(l,"Tailscale refused");return;}
        son_eat(l,2);
        const uint8_t ask[10]={5,1,0,1,(uint8_t)(l->ip>>24),(uint8_t)(l->ip>>16),(uint8_t)(l->ip>>8),(uint8_t)l->ip,(uint8_t)(l->port>>8),(uint8_t)l->port};
        (void)son_put(l,ask,10);l->stage=SON_SOCKS2;
    }
    if(l->stage==SON_SOCKS2&&l->in_n>=2u&&l->in[1]){son_fail(l,"Nobody there");return;}
    if(l->stage==SON_SOCKS2&&l->in_n>=10u){
        const size_t n=l->in[3]==4u?22u:10u;
        if(l->in_n<n)return;
        son_eat(l,n);son_arrived(l);
    }
    while(l->stage==SON_ROOM){                                  /* the relay's lines, until GO */
        const uint8_t *end=memchr(l->in,'\n',l->in_n);
        if(!end){if(l->in_n>80u)son_fail(l,"Not a server of ours");break;}
        const size_t n=(size_t)(end-l->in)+1u;char line[64];
        snprintf(line,sizeof(line),"%.*s",(int)(n-1u<63u?n-1u:63u),(const char*)l->in);son_eat(l,n);
        if(!strncmp(line,"ROOM ",5)&&strlen(line+5)==6u)memcpy(l->room,line+5,7);
        else if(!strcmp(line,"GO")){l->since=now;son_greet(l);}
        else if(!strncmp(line,"NO ",3)){son_fail(l,line+3);return;}
        else if(strcmp(line,"WAIT")){son_fail(l,"Not a server of ours");return;}
    }
    if(l->stage==SON_GREET&&l->in_n>=sizeof(SON_HELLO)-1u){
        if(memcmp(l->in,SON_HELLO,sizeof(SON_HELLO)-1u)){son_lost(l,"Another version",now);return;}
        son_eat(l,sizeof(SON_HELLO)-1u);l->stage=SON_ON;l->since=now;l->why[0]=0;
    }
    if(l->stage!=SON_ROOM&&now-l->heard>SON_SILENCE_MS){son_lost(l,"No word any more",now);return;}
    if(l->stage==SON_ON&&now-l->said>1000u)(void)son_say(l,SON_M_ALIVE,NULL,0,now);
}
/* The next whole message, or 0. It stays where it is until son_heard(). */
static inline unsigned son_hear(SonLink *l,const uint8_t **bytes,size_t *n,uint64_t now){
    if(l->stage!=SON_ON||l->in_n<4u)return 0;
    const size_t size=l->in[1]|(size_t)l->in[2]<<8|(size_t)l->in[3]<<16;
    if(!l->in[0]||l->in[0]>SON_M_ALIVE||size+4u>SON_IN){son_lost(l,"Another version",now);return 0;}
    if(l->in_n<size+4u)return 0;
    if(l->in[0]==SON_M_BYE){son_lost(l,"The other one left",now);return 0;}
    *bytes=l->in+4;*n=size;return l->in[0];
}
static inline void son_heard(SonLink *l,size_t n){if(l->in_n>=n+4u)son_eat(l,n+4u);}
/* "10.3.0.35", "10.3.0.35:43936" or a name: 1 with ip and port. A name may take a moment: menus only. */
static inline int son_address(const char *text,uint16_t port,uint32_t *ip,uint16_t *at){
    char name[128];snprintf(name,sizeof(name),"%s",text);
    char *colon=strrchr(name,':');*at=port;
    if(colon){char *end;const long v=strtol(colon+1,&end,10);if(*end||v<1||v>65535)return 0;*at=(uint16_t)v;*colon=0;}
    struct in_addr a;
    if(inet_pton(AF_INET,name,&a)==1){*ip=ntohl(a.s_addr);return 1;}
    struct addrinfo want,*found=NULL;memset(&want,0,sizeof(want));want.ai_family=AF_INET;want.ai_socktype=SOCK_STREAM;
    if(!name[0]||getaddrinfo(name,NULL,&want,&found)||!found)return 0;
    *ip=ntohl(((struct sockaddr_in*)(void*)found->ai_addr)->sin_addr.s_addr);freeaddrinfo(found);return 1;
}
#endif
