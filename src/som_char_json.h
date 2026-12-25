#ifndef FLXTR_SOM_CHAR_JSON_H
#define FLXTR_SOM_CHAR_JSON_H
/* One character profile as JSON (assets/characters/schemas/person.schema.json),
 * for the creator's EXPORT and IMPORT. Read when the player asks, never while
 * drawing. The same names as tools/som_characters.py. No I/O. */
#include "som_character.h"
#define SOM_CJ_FIELDS 256u
typedef struct { char path[64],value[40];uint8_t kind; } SomCJField;      /* kind: s string, n number, 0 null, o object, a array */
typedef struct { SomCJField f[SOM_CJ_FIELDS];unsigned n;const char *error; } SomCJ;
static inline const char *som_cj_space(const char *p){while(*p==' '||*p=='\n'||*p=='\r'||*p=='\t')p++;return p;}
static inline const char *som_cj_string(const char *p,char *out,size_t cap){      /* p after the opening quote; plain text only */
    size_t n=0;
    while(*p&&*p!='"'){
        if(*p=='\\')return NULL;                                      /* names, ids and colours never need an escape */
        if((unsigned char)*p<32u)return NULL;
        if(n+1u<cap)out[n++]=*p;
        p++;
    }
    out[n]=0;return *p?p+1:NULL;
}
static inline const char *som_cj_value(SomCJ *j,const char *p,const char *path,unsigned depth){
    if(depth>6u||strlen(path)>=sizeof(j->f[0].path)||j->n>=SOM_CJ_FIELDS){j->error="too big";return NULL;}
    SomCJField *f=&j->f[j->n++];snprintf(f->path,sizeof(f->path),"%s",path);f->value[0]=0;
    p=som_cj_space(p);
    if(*p=='"'){f->kind='s';p=som_cj_string(p+1,f->value,sizeof(f->value));if(!p)j->error="bad text";return p;}
    if(*p=='{'||*p=='['){
        const char close=*p=='{'?'}':']';unsigned at=0;f->kind=*p=='{'?'o':'a';
        p=som_cj_space(p+1);
        if(*p==close)return p+1;
        for(;;){
            char key[32],to[96];
            if(close=='}'){
                p=som_cj_space(p);
                if(*p!='"'||!(p=som_cj_string(p+1,key,sizeof(key)))){j->error="a name was expected";return NULL;}
                p=som_cj_space(p);if(*p++!=':'){j->error="':' was expected";return NULL;}
                snprintf(to,sizeof(to),"%s%s%s",path,path[0]?".":"",key);
            }else snprintf(to,sizeof(to),"%s.%u",path,at++);
            if(!(p=som_cj_value(j,p,to,depth+1u)))return NULL;
            p=som_cj_space(p);
            if(*p==',') {p++;continue;}
            if(*p==close)return p+1;
            j->error="',' was expected";return NULL;
        }
    }
    size_t n=0;while(*p&&!strchr(",}] \n\r\t",*p)){if(n+1u<sizeof(f->value))f->value[n++]=*p;p++;}
    f->value[n]=0;f->kind=!strcmp(f->value,"null")?0:'n';
    if(!n){j->error="a value was expected";return NULL;}
    return p;
}
static inline int som_cj_read(SomCJ *j,const char *text){
    j->n=0;j->error=NULL;const char *p=som_cj_space(text);
    if(*p!='{'){j->error="not a profile";return 0;}
    p=som_cj_value(j,p,"",0);
    if(p&&*som_cj_space(p)){j->error="something follows the profile";return 0;}
    return p!=NULL;
}
static inline const SomCJField *som_cj_get(const SomCJ *j,const char *path){
    for(unsigned i=0;i<j->n;i++)if(!strcmp(j->f[i].path,path))return &j->f[i];
    return NULL;
}
static const struct { const char *path;uint8_t slot; } som_cj_items[]={
    {"face.eyes",SOM_LS_EYES},{"face.eyebrows",SOM_LS_BROWS},{"face.beard",SOM_LS_BEARD},{"face.mouth",SOM_LS_MOUTH},{"face.mark",SOM_LS_MARK},{"face.scar",SOM_LS_SCAR},
    {"hair.fringe",SOM_LS_FRINGE},{"hair.rear",SOM_LS_REAR},{"hair.lock",SOM_LS_LOCK}};
static const struct { const char *path;uint8_t channel; } som_cj_colours[]={
    {"skin",SOM_LC_SKIN},{"hair.color",SOM_LC_HAIR},{"hair.highlights",SOM_LC_HIGHLIGHT},{"hair.tips",SOM_LC_TIPS},{"face.eye_color",SOM_LC_EYES},{"face.right_eye_color",SOM_LC_EYE_RIGHT}};
#define SOM_CJ_COUNT(a) (sizeof(a)/sizeof((a)[0]))
/* The profile as the lines som_char_lines reads. Unknown fields are left out: *left counts them. 0: does not fit or no profile. */
static inline size_t som_cj_lines(const SomCJ *j,const SomLookLibrary *lib,char *out,size_t cap,unsigned *left){
    size_t n=0;*left=0;out[0]=0;
#define SOM_CJ_PUT(...) do{const int m_=snprintf(out+n,cap-n,__VA_ARGS__);if(m_<0||(size_t)m_>=cap-n)return 0;n+=(size_t)m_;}while(0)
#define SOM_CJ_ITEM(s,field) do{const SomCJField *f_=(field);char q_[96];const char *id_=f_->value;const SomCJField *side_=NULL,*rgb_=NULL;\
        if(f_->kind=='o'){snprintf(q_,sizeof(q_),"%s.asset",f_->path);const SomCJField *a_=som_cj_get(j,q_);id_=a_?a_->value:"";\
            snprintf(q_,sizeof(q_),"%s.side",f_->path);side_=som_cj_get(j,q_);snprintf(q_,sizeof(q_),"%s.color",f_->path);rgb_=som_cj_get(j,q_);}\
        if(!f_->kind)SOM_CJ_PUT("item %s none\n",som_look_slot_names[s]);\
        else if(som_look_id_ok(id_))SOM_CJ_PUT("item %s %s %s %s\n",som_look_slot_names[s],id_,side_?side_->value:"left",rgb_&&rgb_->value[0]=='#'?rgb_->value+1:"");\
        else ++*left;}while(0)
#define SOM_CJ_COLOUR(ch,f) SOM_CJ_PUT("colour %s %s\n",som_look_channel_names[ch],(f)->kind=='s'&&(f)->value[0]=='#'?(f)->value+1:"none")
    static const char *const plain[][2]={{"body","body"},{"occupation","job"},{"faction","faction"},{"age","age"},{"active_outfit","wear"}};
    const SomCJField *f=som_cj_get(j,"seed");
    if(f)SOM_CJ_PUT("seed %s\n",!strncmp(f->value,"0x",2)?f->value+2:f->value);
    for(unsigned i=0;i<SOM_CJ_COUNT(plain);i++)if((f=som_cj_get(j,plain[i][0]))&&f->kind=='s')SOM_CJ_PUT("%s %s\n",plain[i][1],f->value);
    if((f=som_cj_get(j,"build"))){const int b=som_look_name_index(som_look_build_names,SOM_BUILDS,f->value);if(b>=0)SOM_CJ_PUT("build %d\n",b);else ++*left;}
    if(som_cj_get(j,"proportions.6")){SOM_CJ_PUT("shape");for(unsigned i=0;i<SOM_SH_COUNT;i++){char q[24];snprintf(q,sizeof(q),"proportions.%u",i);f=som_cj_get(j,q);SOM_CJ_PUT(" %s",f?f->value:"0");}SOM_CJ_PUT("\n");}
    if((f=som_cj_get(j,"hair.base"))&&som_look_id_ok(f->value))SOM_CJ_PUT("hair %s\n",f->value);
    for(unsigned i=0;i<SOM_CJ_COUNT(som_cj_colours);i++)if((f=som_cj_get(j,som_cj_colours[i].path)))SOM_CJ_COLOUR(som_cj_colours[i].channel,f);
    for(unsigned i=0;i<SOM_CJ_COUNT(som_cj_items);i++)if((f=som_cj_get(j,som_cj_items[i].path)))SOM_CJ_ITEM(som_cj_items[i].slot,f);
    for(unsigned i=0;i<16u;i++){
        char q[32];snprintf(q,sizeof(q),"accessories.%u",i);if(!(f=som_cj_get(j,q)))break;
        snprintf(q,sizeof(q),"accessories.%u.asset",i);const SomCJField *a=som_cj_get(j,q);const int at=a?som_look_find(lib,a->value):-1;
        if(at<0)++*left;else SOM_CJ_ITEM(lib->asset[at].slot,f);
    }
    for(unsigned x=0;x<SOM_CT_COUNT;x++){
        char q[64];snprintf(q,sizeof(q),"outfits.%s",som_ct_names[x]);if(!som_cj_get(j,q))continue;
        snprintf(q,sizeof(q),"outfits.%s.replace",som_ct_names[x]);f=som_cj_get(j,q);
        SOM_CJ_PUT("dress %s %s\n",som_ct_names[x],f&&!strcmp(f->value,"true")?"new":"on");
        for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++){snprintf(q,sizeof(q),"outfits.%s.colors.%s",som_ct_names[x],som_look_channel_names[som_dress_channels[i]]);if((f=som_cj_get(j,q)))SOM_CJ_COLOUR(som_dress_channels[i],f);}
        for(unsigned i=0;i<SOM_DRESS_SLOTS;i++){snprintf(q,sizeof(q),"outfits.%s.%s",som_ct_names[x],som_look_slot_names[som_dress_slots[i]]);if((f=som_cj_get(j,q)))SOM_CJ_ITEM(som_dress_slots[i],f);}
    }
    return n;
}
static inline size_t som_cj_item(char *out,size_t cap,size_t n,const SomLookItem *t){
    if(!t->id[0])SOM_CJ_PUT("null");
    else{SOM_CJ_PUT("{\"asset\": \"%s\", \"side\": \"%s\"",t->id,som_look_side_names[t->side%SOM_SIDES]);
        if(t->colour.set)SOM_CJ_PUT(", \"color\": \"#%02X%02X%02X\"",t->colour.r,t->colour.g,t->colour.b);
        SOM_CJ_PUT("}");}
    return n;
}
/* Somebody in full, as a file for assets/characters/npcs. */
static inline size_t som_cj_write(const SomCast *c,const SomCharacter *p,char *out,size_t cap){
    size_t n=0;const SomAppearance *a=&p->look;
#define SOM_CJ_ADD(t) do{n=som_cj_item(out,cap,n,t);if(!n)return 0;}while(0)
    char id[32];snprintf(id,sizeof(id),"%s",p->id[0]?p->id:"somebody");
    SOM_CJ_PUT("{\n \"id\": \"%s\",\n \"name\": \"%s\",\n \"class\": \"%s\"",id,p->name[0]?p->name:"Nobody",som_pc_names[p->cls%SOM_PC_CLASSES]);
    if(p->cls==SOM_PC_VILLAGER&&p->key){const uint32_t k=p->key-1u;SOM_CJ_PUT(",\n \"bind\": [{\"map\": %u, \"record\": %u, \"kind\": \"%02X\"}]",(unsigned)(k>>14),(unsigned)(k>>8&63u),(unsigned)(k&255u));}
    else if(p->key)SOM_CJ_PUT(",\n \"key\": \"%x\"",(unsigned)p->key);
    if(p->seed)SOM_CJ_PUT(",\n \"seed\": \"0x%08x\"",(unsigned)p->seed);
    if(p->body<c->bodies)SOM_CJ_PUT(",\n \"body\": \"%s\"",c->body[p->body].id);
    if(p->job<c->jobs)SOM_CJ_PUT(",\n \"occupation\": \"%s\"",c->job[p->job].id);
    if(p->faction<c->factions)SOM_CJ_PUT(",\n \"faction\": \"%s\"",c->faction[p->faction].id);
    SOM_CJ_PUT(",\n \"age\": \"%s\"",som_age_names[p->age%SOM_AGES]);
    if(p->body<c->bodies&&c->body[p->body].builds){
        SOM_CJ_PUT(",\n \"build\": \"%s\",\n \"proportions\": [",som_look_build_names[a->build%SOM_BUILDS]);
        for(unsigned i=0;i<SOM_SH_COUNT;i++)SOM_CJ_PUT("%s%d",i?", ":"",a->shape[i]);
        SOM_CJ_PUT("]");
    }
    if(a->colour[SOM_LC_SKIN].set)SOM_CJ_PUT(",\n \"skin\": \"#%02X%02X%02X\"",a->colour[SOM_LC_SKIN].r,a->colour[SOM_LC_SKIN].g,a->colour[SOM_LC_SKIN].b);
    for(unsigned part=0;part<2u;part++){
        const char *head=part?"hair.":"face.";int any=0;
        SOM_CJ_PUT(",\n \"%.4s\": {",head);
        if(part){SOM_CJ_PUT("\"base\": \"%s\"",a->hair);any=1;}
        for(unsigned i=0;i<SOM_CJ_COUNT(som_cj_colours);i++)if(!strncmp(som_cj_colours[i].path,head,5)){
            const SomLookColour *t=&a->colour[som_cj_colours[i].channel];
            if(!t->set)SOM_CJ_PUT("%s\"%s\": null",any?", ":"",som_cj_colours[i].path+5);      /* said, so nothing is made up for it */
            else SOM_CJ_PUT("%s\"%s\": \"#%02X%02X%02X\"",any?", ":"",som_cj_colours[i].path+5,t->r,t->g,t->b);
            any=1;}
        for(unsigned i=0;i<SOM_CJ_COUNT(som_cj_items);i++)if(!strncmp(som_cj_items[i].path,head,5)){
            SOM_CJ_PUT("%s\"%s\": ",any?", ":"",som_cj_items[i].path+5);SOM_CJ_ADD(&a->item[som_cj_items[i].slot]);any=1;}
        SOM_CJ_PUT("}");
    }
    int any=0;
    for(unsigned x=0;x<SOM_CT_COUNT;x++)if(p->dress[x].set){
        const SomDress *d=&p->dress[x];int inner=0;
        SOM_CJ_PUT("%s\n  \"%s\": {\"replace\": true",any?",":",\n \"outfits\": {",som_ct_names[x]);any=1;
        for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++)if(d->colour[i].set){SOM_CJ_PUT("%s\"%s\": \"#%02X%02X%02X\"",inner?", ":", \"colors\": {",som_look_channel_names[som_dress_channels[i]],d->colour[i].r,d->colour[i].g,d->colour[i].b);inner=1;}
        if(inner)SOM_CJ_PUT("}");
        for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)if(d->item[i].id[0]){SOM_CJ_PUT(",\n   \"%s\": ",som_look_slot_names[som_dress_slots[i]]);SOM_CJ_ADD(&d->item[i]);}
        SOM_CJ_PUT("}");
    }
    if(any)SOM_CJ_PUT("}");
    static const uint8_t more[]={SOM_LS_ORNAMENT,SOM_LS_FACE,SOM_LS_EAR};any=0;
    for(unsigned i=0;i<sizeof(more);i++)if(a->item[more[i]].id[0]){SOM_CJ_PUT("%s",any?", ":",\n \"accessories\": [");SOM_CJ_ADD(&a->item[more[i]]);any=1;}
    if(any)SOM_CJ_PUT("]");
    if(p->outfit)SOM_CJ_PUT(",\n \"active_outfit\": \"%s\"",som_ct_names[(p->outfit-1u)%SOM_CT_COUNT]);
    SOM_CJ_PUT("\n}\n");
#undef SOM_CJ_ADD
    return n;
}
#undef SOM_CJ_PUT
#undef SOM_CJ_ITEM
#undef SOM_CJ_COLOUR
#undef SOM_CJ_COUNT
#endif
