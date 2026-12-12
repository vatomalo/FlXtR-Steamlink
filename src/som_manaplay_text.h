#ifndef FLXTR_SOM_MANAPLAY_TEXT_H
#define FLXTR_SOM_MANAPLAY_TEXT_H
/* ManaPlay dialogue (spec 10): words for a structured statement. The
 * statement is authoritative; a template only says what its fields say,
 * in one of several voices chosen by the statement's confidence and id. An
 * optional language model may later rephrase the same fields, never add to
 * them. */
#include "som_manaplay.h"
#include <stdio.h>

static inline const char *mp_text_name(const MpSeat *seats,unsigned n,unsigned who){
    return who<n?seats[who].name:"nobody";
}
static inline size_t mp_text_stmt(char *out,size_t cap,const MpPublic *p,const MpSeat *seats,
                                  const MpRuleset *r,const MpStmt *st){
    if(!out||!cap)return 0;
    const unsigned n=p->n,v=(st->id+st->speaker)%3u;
    const int sure=st->confidence>=65;
    const char *a=mp_text_name(seats,n,st->subject),*b=mp_text_name(seats,n,st->subject2);
    const char *role=st->role<r->nroles?r->roles[st->role].name:"nobody";
    const char *grp=st->value<r->ngroups?r->group_names[st->value]:"something";
    int k=0;
    switch(st->type){
    case MP_S_CLAIM_ROLE:
        k=snprintf(out,cap,v==0?"I'm the %s.":v==1?"Fine. I am the %s, if you must know.":"You should know I'm the %s.",role);break;
    case MP_S_CONFESS:k=snprintf(out,cap,"...All right. I'm the %s.",role);break;
    case MP_S_INVEST:
        if(v==0)k=snprintf(out,cap,"Night %u I looked into %s: their work %s.",st->night,a,grp);
        else if(v==1)k=snprintf(out,cap,"I checked %s on night %u. Someone who %s.",a,st->night,grp);
        else k=snprintf(out,cap,"%s %s - that's what I found on night %u.",a,grp,st->night);
        break;
    case MP_S_WATCH:
        if(st->subject2==MP_NONE)k=snprintf(out,cap,"I watched %s's door on night %u. Nobody came.",a,st->night);
        else if(v==0)k=snprintf(out,cap,"I watched %s's house on night %u and saw %s go in.",a,st->night,b);
        else if(v==1)k=snprintf(out,cap,"On night %u someone visited %s: %s. I was watching.",st->night,a,b);
        else k=snprintf(out,cap,"%s came to %s's place on night %u. I saw it.",b,a,st->night);
        break;
    case MP_S_TRACK:
        if(st->subject2==MP_NONE)k=snprintf(out,cap,"I followed %s on night %u. They stayed home.",a,st->night);
        else if(v==2)k=snprintf(out,cap,"%s went to %s's on night %u. I was right behind them.",a,b,st->night);
        else k=snprintf(out,cap,"I followed %s on night %u - straight to %s.",a,st->night,b);
        break;
    case MP_S_MENTAL:
        k=st->value?snprintf(out,cap,"%s meant someone harm on night %u. I felt it.",a,st->night):
                    snprintf(out,cap,"%s's mind was quiet on night %u. No harm in it.",a,st->night);
        break;
    case MP_S_ALIBI:
        if(st->subject2==MP_NONE)k=snprintf(out,cap,v==0?"Night %u? I stayed home.":"I never left my house on night %u.",st->night);
        else k=snprintf(out,cap,"On night %u I was at %s's.",st->night,mp_text_name(seats,n,st->subject2-2u));
        break;
    case MP_S_ACCUSE:
        k=snprintf(out,cap,sure?(v==0?"It's %s. I'd stake my name on it.":v==1?"%s is one of them. I'm sure of it.":
                                       "Open your eyes - %s is lying to all of us."):
                               (v==0?"I don't trust %s.":v==1?"Something about %s doesn't add up.":"Has anyone else been watching %s?"),a);
        break;
    case MP_S_DEFEND:
        k=snprintf(out,cap,v==0?"Leave %s alone. They've done nothing wrong.":v==1?"I believe %s.":"You've got the wrong one - not %s.",a);
        break;
    case MP_S_CONTRADICT:{
        const MpStmt *o=st->ref<p->nst?&p->st[st->ref]:NULL;
        if(o&&o->type==MP_S_ALIBI)k=snprintf(out,cap,"That makes no sense, %s. Your story about night %u doesn't match what was seen.",a,o->night);
        else if(o&&o->type==MP_S_CLAIM_ROLE)k=snprintf(out,cap,"%s, you can't be the %s. Someone else already is.",a,
                                                      o->role<r->nroles?r->roles[o->role].name:"one");
        else k=snprintf(out,cap,"%s, what you told us doesn't fit with the rest.",a);
        break;}
    case MP_S_VOTE_REC:k=snprintf(out,cap,"I say we put %s on trial.",a);break;
    case MP_S_QUESTION:k=snprintf(out,cap,"%s, where were you last night?",a);break;
    case MP_S_ASK_CLAIM:k=snprintf(out,cap,"%s, what do you actually do around here?",a);break;
    case MP_S_AGREE:k=snprintf(out,cap,"Agreed.");break;
    case MP_S_DISAGREE:k=snprintf(out,cap,"No, I don't think so.");break;
    case MP_S_DENY:k=snprintf(out,cap,v==0?"That's not true.":v==1?"I didn't do anything!":"You've got it wrong.");break;
    case MP_S_SAVED:k=snprintf(out,cap,"Someone came for %s on night %u. I kept them alive.",a,st->night);break;
    case MP_S_MEDIUM:k=snprintf(out,cap,"%s spoke to me from beyond. They whispered one name: %s.",a,b);break;
    case MP_S_ASK_PROTECT:k=snprintf(out,cap,"If anyone can protect me tonight, please do.");break;
    case MP_S_REVISE:k=snprintf(out,cap,v==0?"I misspoke earlier. Let me put it straight.":"All right, I left something out before - it's not what it looks like.");break;
    default:k=snprintf(out,cap,"...");break;
    }
    return k<0?0u:(size_t)k<cap?(size_t)k:cap-1u;
}
#endif
