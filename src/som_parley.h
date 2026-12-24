#ifndef FLXTR_SOM_PARLEY_H
#define FLXTR_SOM_PARLEY_H
/* What the generals say, and what comes of it (directive 2026-12-22,
 * section 5). Pure: records in, words and outcomes out.
 *
 * A general speaks from its own record only: its temperament (fixed by its
 * identity), how the party hurt and escaped it, truces kept and broken, its
 * camp's lost supplies, who slew its predecessor, and which general of the
 * rival faction the party has felled. Nothing else is known to it.
 *
 * Words use the letters of the game's own font (no digits). A box holds 96
 * letters, a question with its answers 66 (the event script's room). */
#include "som_general.h"

enum {SOM_PAR_PROUD,SOM_PAR_CUNNING,SOM_PAR_CRUEL,SOM_PAR_HONOUR,SOM_PAR_WEARY,SOM_PAR_WILD,SOM_PAR_TEMPERS};
static const char *const som_par_temper_names[SOM_PAR_TEMPERS]={"proud","cunning","cruel","honourable","weary","wild"};
/* natural, goblin, wolf, undead, ninja, imperial */
static inline unsigned som_par_temper(const SomGeneral *g){
    static const uint8_t t[SOM_FAC_COUNT][4]={
        {SOM_PAR_WILD,SOM_PAR_WEARY,SOM_PAR_WILD,SOM_PAR_HONOUR},
        {SOM_PAR_CUNNING,SOM_PAR_PROUD,SOM_PAR_CRUEL,SOM_PAR_WEARY},
        {SOM_PAR_WILD,SOM_PAR_PROUD,SOM_PAR_HONOUR,SOM_PAR_CRUEL},
        {SOM_PAR_WEARY,SOM_PAR_CRUEL,SOM_PAR_HONOUR,SOM_PAR_WEARY},
        {SOM_PAR_CUNNING,SOM_PAR_HONOUR,SOM_PAR_CRUEL,SOM_PAR_CUNNING},
        {SOM_PAR_HONOUR,SOM_PAR_PROUD,SOM_PAR_WEARY,SOM_PAR_CUNNING}};
    return t[g->faction<SOM_FAC_COUNT?g->faction:0u][som_eco_mix(g->id^0x7A11C0DEu,g->gen)%4u];
}
static inline unsigned som_par_rival(unsigned faction){
    static const uint8_t r[SOM_FAC_COUNT]={SOM_FAC_UNDEAD,SOM_FAC_WOLF,SOM_FAC_GOBLIN,SOM_FAC_NATURAL,SOM_FAC_KNIGHT,SOM_FAC_NINJA};
    return r[faction<SOM_FAC_COUNT?faction:0u];
}
typedef struct {
    unsigned lost;             /* supplies of its camp that are gone */
    char rival[24];            /* a felled general of the rival faction, "" none */
    char before[24];           /* its predecessor, "" for the first of its camp */
    unsigned standing;         /* heroes on their feet */
} SomParFacts;
/* "GRUK" -> "Gruk", "OLD THORN" -> "Old Thorn" */
static inline void som_par_name(const char *in,char *out,size_t size){
    size_t n=0;int first=1;
    for(;in&&*in&&n+1<size;in++){
        char c=*in;if(!first&&c>='A'&&c<='Z')c=(char)(c+32);
        first=c==' ';out[n++]=c;
    }
    if(size)out[n]=0;
}
static inline void som_par_facts(SomParFacts *f,const SomGeneral *all,unsigned count,const SomGeneral *g,uint32_t seed){
    memset(f,0,sizeof(*f));
    for(unsigned i=0;i<count;i++){
        const SomGeneral *o=&all[i];
        if(!o->id||o->faction!=som_par_rival(g->faction)||som_gen_arena(o))continue;
        if(o->status==SOM_GEN_DEAD){som_par_name(o->name,f->rival,sizeof(f->rival));break;}
    }
    if(g->gen){char n[24];som_eco_general_name(g->faction,g->id,g->gen-1u,seed,n,sizeof(n),NULL,0);snprintf(f->before,sizeof(f->before),"%s",n);}
}
static const char *const som_par_weapons[8]={"fists","sword","axe","spear","whip","bow","boomerang","javelin"};
static const char *const som_par_heroes[3]={"boy","girl","sprite"};

/* ---- the greeting: who it is and what it remembers ---------------------- */
static inline const char *som_par_style(const SomGeneral *g){
    static const char *const say[SOM_GEN_HABITS]={
        "You hide behind your guard. I will break it.","You rush in blindly. I will wait.",
        "You strike and run. Not this time.","You strike from afar. I will close in.",
        "You dodge to the left. Always the left.","You dodge to the right. Always the right.",
        "Your shadows do not fool me now.","You swing at air. I will use that."};
    unsigned best=0,most=39u;
    for(unsigned h=0;h<SOM_GEN_HEROES;h++)for(unsigned k=0;k<SOM_GEN_HABITS;k++)
        if(g->habit[h][k]>most){most=g->habit[h][k];best=k+1u;}
    return best?say[best-1u]:NULL;
}
static inline void som_par_greeting(const SomGeneral *g,const SomParFacts *f,char *out,size_t size){
    static const char *const first[SOM_FAC_COUNT]={
        "These woods are old, and they are mine to keep.","Our hoard! Our hollow! Who said you could come?",
        "The pack smells you. You walk on our hunting ground.","The dead were at rest here until you came.",
        "No one walks this road unseen. State your business.","Halt! This post is held by order of the Empire."};
    char name[24];som_par_name(g->name,name,sizeof(name));
    const char *style=som_par_style(g);
    if(g->broken)snprintf(out,size,"%s:You broke our truce. I do not forget.",name);
    else if(g->spared)snprintf(out,size,"%s:You spared me once. I am still in your debt.",name);
    else if(g->truces)snprintf(out,size,"%s:You kept the peace. Speak, then.",name);
    else if(g->wins)snprintf(out,size,"%s:You again? I left you in the dust last time.",name);
    else if(g->defeats&&g->nemesis>=0)
        snprintf(out,size,"%s:The %s with the %s! I carry that scar still.",name,som_par_heroes[g->by<3u?g->by:0u],som_par_weapons[g->nemesis&7]);
    else if(!g->met&&f->before[0]&&g->slain_with<8u)
        snprintf(out,size,"%s:%s fell to your %s. This camp is mine now.",name,f->before,som_par_weapons[g->slain_with]);
    else if(!g->met&&f->before[0])snprintf(out,size,"%s:%s is dead by your hand. This camp is mine now.",name,f->before);
    else if(f->lost)snprintf(out,size,"%s:Our stores lie broken. Was that you?",name);
    else if(f->rival[0])snprintf(out,size,"%s:So you are the ones who felled %s.",name,f->rival);
    else if(g->met&&style)snprintf(out,size,"%s:%s",name,style);
    else if(g->met)snprintf(out,size,"%s:Back again. You ran from me before.",name);
    else snprintf(out,size,"%s:%s",name,first[g->faction<SOM_FAC_COUNT?g->faction:0u]);
}

/* ---- the question and its answers --------------------------------------- */
enum {SOM_PAR_FIGHT,SOM_PAR_TALK,SOM_PAR_THREATEN,SOM_PAR_GO,SOM_PAR_JOIN,SOM_PAR_SPARE,SOM_PAR_NOMERCY,SOM_PAR_CHOICES};
static const char *const som_par_choice_names[SOM_PAR_CHOICES]={"Fight","Talk","Threaten","Go","Join me","Spare","No mercy"};
static inline unsigned som_par_question(const SomGeneral *g,int yield,char *out,size_t size,uint8_t act[4]){
    static const char *const ask[SOM_PAR_TEMPERS]={
        "Kneel, or draw your blade.","We could be of use to each other.","Beg. It will be fun.",
        "Choose with honour.","I tire of war. What do you want?","Grrr! Prey or pack?"};
    static const char *const beg[SOM_PAR_TEMPERS]={
        "Enough! You have bested me.","Wait! Alive, I am worth more.","Mercy! I beg you!",
        "I yield. My life is yours.","Let it end. I yield.","Hrrr. The fight is out of me."};
    const unsigned t=som_par_temper(g);
    snprintf(out,size,"%s",yield?beg[t]:ask[t]);
    if(yield){act[0]=SOM_PAR_SPARE;act[1]=SOM_PAR_NOMERCY;return 2;}
    act[0]=SOM_PAR_FIGHT;act[1]=g->relation>=2&&!g->broken?SOM_PAR_JOIN:SOM_PAR_TALK;act[2]=SOM_PAR_THREATEN;act[3]=SOM_PAR_GO;
    return 4;
}

/* ---- what comes of an answer -------------------------------------------- */
enum {SOM_PAR_BATTLE,      /* it fights */
      SOM_PAR_TRUCE,       /* the camp withdraws in peace */
      SOM_PAR_COWED,       /* the camp flees */
      SOM_PAR_PASSAGE,     /* the camp stands still while the party walks on */
      SOM_PAR_ALLY,        /* it fights beside the party for a while */
      SOM_PAR_MERCY};      /* it leaves with its life, and leaves something behind */
static const char *const som_par_outcome_names[]={"battle","truce","cowed","passage","ally","mercy"};
/* What it thinks of peace with the party, and of a threat from it. */
static inline int som_par_trust(const SomGeneral *g,const SomParFacts *f){
    static const int8_t t[SOM_PAR_TEMPERS]={-1,1,-3,2,2,-2};
    return t[som_par_temper(g)]+g->relation+(f->rival[0]?2:0)-(int)(f->lost>3u?3u:f->lost)-(f->before[0]&&!g->truces?1:0)-2*(int)(g->broken>2u?2u:g->broken);
}
static inline int som_par_fear(const SomGeneral *g,const SomParFacts *f){
    static const int8_t t[SOM_PAR_TEMPERS]={-2,1,-1,-1,2,0};
    return t[som_par_temper(g)]+(int)f->standing-1+(int)(g->defeats>2u?2u:g->defeats)+(f->before[0]?1:0)+(f->rival[0]?1:0)-
           (int)(g->wins>2u?2u:g->wins)-(int)(g->rank-1u);
}
#define SOM_PAR_TRUST_NEEDED 3
#define SOM_PAR_FEAR_NEEDED 4
/* roll: 0..3 (the caller's; the same roll gives the same answer). */
static inline unsigned som_par_resolve(SomGeneral *g,const SomParFacts *f,unsigned choice,unsigned roll,uint32_t now,
                                       char *reply,size_t size){
    const unsigned t=som_par_temper(g);
    unsigned out=SOM_PAR_BATTLE;const char *say="";int change=0;
    switch(choice){
    case SOM_PAR_TALK:
        if(som_par_trust(g,f)+(int)(roll&3u)>=SOM_PAR_TRUST_NEEDED){
            out=SOM_PAR_TRUCE;change=2;if(g->truces<255u)g->truces++;
            say=f->rival[0]?"My enemy's enemy. We will not stand in your way.":t==SOM_PAR_CUNNING?"A fair bargain. We were never here.":
                t==SOM_PAR_HONOUR?"You speak well. My word on it: peace.":"Then go in peace. We will move on.";
        }else say=f->lost?"You break our stores and speak of peace?":g->broken?"I heard your word once. Never again.":
                  t==SOM_PAR_CRUEL?"Ha! Talk to my blade instead.":"Words are cheap. Defend yourself!";
        break;
    case SOM_PAR_THREATEN:
        if(som_par_fear(g,f)+(int)(roll&3u)>=SOM_PAR_FEAR_NEEDED){
            out=SOM_PAR_COWED;change=-1;
            say=f->before[0]?"I saw what you did to the last one. We are leaving!":"Those eyes... Fall back! All of you!";
        }else{change=-2;say=t==SOM_PAR_PROUD?"You dare? I will have your head!":"Big words. Let us see the rest of you!";}
        break;
    case SOM_PAR_GO:
        if(t==SOM_PAR_CRUEL&&g->relation<1){say="Leaving so soon? I think not!";break;}
        out=SOM_PAR_PASSAGE;
        say=t==SOM_PAR_PROUD?"Run along, then. Quickly.":t==SOM_PAR_WILD?"Hrrr. Go. Do not turn back.":"Walk on. Blades down, and no one is hurt.";
        break;
    case SOM_PAR_JOIN:out=SOM_PAR_ALLY;change=0;say="For a while, then. I fight at your side!";break;
    case SOM_PAR_SPARE:
        out=SOM_PAR_MERCY;change=3;if(g->spared<255u)g->spared++;
        say=t==SOM_PAR_CRUEL?"Soft. But I will take it.":"I will remember this. Take what we have here.";break;
    case SOM_PAR_NOMERCY:change=-1;say=t==SOM_PAR_HONOUR?"So be it. I die standing.":"Then I take you with me!";break;
    default:change=t==SOM_PAR_HONOUR?1:0;say=t==SOM_PAR_HONOUR?"Well said. Come!":t==SOM_PAR_WEARY?"As you wish. Come.":"Ha! To arms!";break;
    }
    int r=g->relation+change;g->relation=(int8_t)(r>4?4:r<-4?-4:r);
    g->met=1;g->talked_at=now;g->last=(uint8_t)out;
    char name[24];som_par_name(g->name,name,sizeof(name));
    snprintf(reply,size,"%s:%s",name,say);
    return out;
}
/* The party struck a camp that had let it pass. */
static inline void som_par_betrayed(SomGeneral *g){
    if(g->broken<255u)g->broken++;
    g->relation=(int8_t)(g->relation-3<-4?-4:g->relation-3);g->last=SOM_PAR_BATTLE;
}
/* The camp leaves the field alive: this visit is over, the record stays. */
static inline void som_par_withdraw(SomGeneral *g,SomGeneralLive *l){
    g->encounters++;
    for(int w=0;w<8;w++)g->damage[w]+=l->damage[w];
    const int most=som_gen_heaviest(l->damage);
    if(most>=0)g->nemesis=most;
    l->slot=-1;l->done=1;
}
/* A box again only after five minutes of world time: until then the last
 * word stands (peace: they let you pass; else they fight at once). */
#define SOM_PAR_AGAIN (5u*SOM_GEN_MINUTE)
static inline int som_par_wants_talk(const SomGeneral *g,uint32_t now){
    return !g->met||now<g->talked_at||now-g->talked_at>=SOM_PAR_AGAIN;
}
static inline int som_par_at_peace(const SomGeneral *g){
    return g->met&&!g->broken&&(g->last==SOM_PAR_TRUCE||g->last==SOM_PAR_ALLY||g->last==SOM_PAR_MERCY);
}
/* It gives up at three tenths of its health; the proud never do. */
static inline int som_par_yields(const SomGeneral *g,unsigned hp,unsigned max){
    return hp&&max>=20u&&hp*10u<=max*3u&&som_par_temper(g)!=SOM_PAR_PROUD&&g->broken<2u;
}

/* ---- cries in battle: one short line over its head, nothing stops -------- */
enum {SOM_CRY_START,SOM_CRY_HURT,SOM_CRY_SCAR,SOM_CRY_ALONE,SOM_CRY_HERO_DOWN,SOM_CRY_STORES,SOM_CRY_BETRAYED,SOM_CRY_WON,
      SOM_CRY_PEACE,SOM_CRY_COUNT};
static inline const char *som_par_cry(const SomGeneral *g,unsigned what,unsigned roll){
    static const char *const say[SOM_CRY_COUNT][3]={
        {"To arms!","With me!","Now!"},{"Is that all?","You will pay!","Hold the line!"},
        {"Not that blade again!","I know that weapon!","Keep it away from me!"},
        {"I need no one!","For the fallen!","Alone, then!"},{"One down!","Stay down!","Who is next?"},
        {"Our stores!","Thieves!","Protect the camp!"},{"Traitors!","So much for your word!","Liars!"},
        {"The field is ours!","Remember my name!","Too easy."},{"Go in peace.","Pass, friend.","We keep our word."}};
    static const char *const wild[SOM_CRY_COUNT]={"Rrraaah!","Grrr!","Yelp! That!","Awoo!","Prey!","Ours! Ours!","Bad pack!","Awooo!","Hrrr. Pass."};
    if(what>=SOM_CRY_COUNT)return "";
    return som_par_temper(g)==SOM_PAR_WILD?wild[what]:say[what][roll%3u];
}

/* ---- orders in battle: said when the cohort is really given them ---------- */
enum {SOM_CALL_ADVANCE,SOM_CALL_RETREAT,SOM_CALL_COVER,SOM_CALL_PROTECT,SOM_CALL_FOCUS,SOM_CALL_MARK,SOM_CALL_KNOWN,SOM_CALL_COUNT};
static const char *const som_call_names[SOM_CALL_COUNT]={"advance","retreat","cover me","protect","focus","mark","known"};
/* `whom`: the one to protect (their part in the camp) or the class of the hero meant. */
static inline void som_par_call(const SomGeneral *g,unsigned what,const char *whom,unsigned roll,char *out,size_t size){
    static const char *const say[SOM_CALL_COUNT][3]={
        {"Forward! At them!","Attack! Now!","Take them!"},{"Fall back!","Retreat! Behind me!","Back! All of you!"},
        {"To me! Cover me!","Shield your chief!","Stand between us!"},{"Protect the %s!","Guard our %s!","The %s! Cover them!"},
        {"Throwers, at the %s!","Bring down their %s!","Aim for the %s!"},{"Leave me the %s!","The %s is mine!","You take the others!"},
        {"That %s hurt me before!","You again, %s!","I know that %s!"}};
    static const char *const wild[SOM_CALL_COUNT]={"Awooo! Hunt!","Grrr! Back!","Pack! To me!","Guard the %s!","Rrr! The %s!","Mine! That %s!","Grrr! That %s!"};
    char name[20];size_t n=0;
    for(;whom&&whom[n]&&n+1u<sizeof(name);n++)name[n]=whom[n]>='A'&&whom[n]<='Z'?(char)(whom[n]+32):whom[n];
    name[n]=0;if(what>=SOM_CALL_COUNT){if(size)out[0]=0;return;}
    const char *f=som_par_temper(g)==SOM_PAR_WILD?wild[what]:say[what][roll%3u];
    const char *at=strstr(f,"%s");
    if(at)snprintf(out,size,"%.*s%s%s",(int)(at-f),f,name,at+2);else snprintf(out,size,"%s",f);
}
/* A soldier answers an order. `hurt`: badly. */
static inline const char *som_par_reply(const SomGeneral *g,unsigned what,int hurt,unsigned roll){
    static const char *const yes[SOM_FAC_COUNT][3]={{"Hrrm!","Rrr!","Hoo!"},{"Yes, chief!","Hee hee! Yes!","Right, boss!"},{"Awoo!","Grrr!","Arooo!"},
        {"...","Uhhh...","Yesss..."},{"Understood.","At once.","As you say."},{"Yes, captain!","Sir!","As ordered!"}};
    static const char *const run[3]={"Run!","Away from here!","They are too strong!"},*const bad[3]={"I am hurt!","I cannot hold!","Help me!"};
    const unsigned f=g->faction<SOM_FAC_COUNT?g->faction:0u;
    if(f==SOM_FAC_WOLF||f==SOM_FAC_NATURAL)return yes[f][roll%3u];
    return what==SOM_CALL_RETREAT?run[roll%3u]:hurt?bad[roll%3u]:yes[f][roll%3u];
}
/* Before the party shows itself: the general and one of its soldiers, about
 * what is on record. Turn 0, 1, 2...; returns 1 the general speaks, 2 the
 * soldier, 0 the talk is over. */
static inline unsigned som_par_camp_talk(const SomGeneral *g,const SomParFacts *f,unsigned turn,char *out,size_t size){
    const unsigned t=som_par_temper(g);
    const int hard=t==SOM_PAR_PROUD||t==SOM_PAR_CRUEL||t==SOM_PAR_WILD;
    if(size)out[0]=0;
    if(turn>2u)return 0;
#define SAY(...) snprintf(out,size,__VA_ARGS__)
    if(f->lost){
        if(turn==0u)SAY("Who was guarding our stores?");else if(turn==1u)SAY("We were, chief. We could not stop them.");
        else if(hard)SAY("Useless! All of you!");else SAY("Then guard what is left.");
    }else if(g->broken){
        if(turn==0u)SAY("They gave their word, and struck.");else if(turn==1u)SAY("Will you talk to them again?");
        else if(hard)SAY("With my blade!");else SAY("Never again.");
    }else if(f->before[0]){
        if(turn==0u)SAY("%s is gone. I lead now.",f->before);else if(turn==1u)SAY("%s would have known what to do.",f->before);
        else if(hard)SAY("Then go and join %s!",f->before);else SAY("Perhaps. Now you have me.");
    }else if(g->spared){
        if(turn==0u)SAY("They had me beaten, and let me live.");else if(turn==1u)SAY("Why would they?");
        else if(hard)SAY("Because they are soft.");else SAY("I still think about that.");
    }else if(g->wins){
        if(turn==0u)SAY("We beat them before.");else if(turn==1u)SAY("And if they come back?");
        else if(hard)SAY("Then we do it again!");else SAY("Then stay close to me.");
    }else if(g->nemesis>=0&&g->encounters){
        if(turn==0u)SAY("Watch out for the %s they carry.",som_par_weapons[g->nemesis&7]);else if(turn==1u)SAY("The one that hurt you?");
        else if(hard)SAY("Silence!");else SAY("That one. Keep your distance.");
    }else if(f->rival[0]){
        if(turn==0u)SAY("%s has fallen, I hear.",f->rival);else if(turn==1u)SAY("Our enemy? Who did it?");
        else SAY("Someone we should fear.");
    }else{
        if(turn==0u)SAY("Anything on the road?");else if(turn==1u)SAY("Nothing moves, chief.");
        else if(hard)SAY("Then look harder!");else SAY("Good. Stay awake.");
    }
#undef SAY
    return turn==1u?2u:1u;
}
#endif
