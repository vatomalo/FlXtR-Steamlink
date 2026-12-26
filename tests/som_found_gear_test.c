/* Found gear (src/som_found_gear.h): what is found, its record, wearing it. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_gear_load.h"
#include "../src/som_look_base.h"
static SomLookLibrary lib;
/* A look in these pieces. */
static SomLoad worn(const char *const *id){
    SomAppearance a;som_appearance_init(&a);
    for(;*id;id++){const int i=som_look_find(&lib,*id);assert(i>=0);som_look_id_set(a.item[lib.asset[i].slot].id,*id);}
    return som_load_of(&lib,&a);
}
static void what_it_does(void){
    unsigned used[SOM_MATERIAL_KINDS]={0},ninja=2,sword=0;
    for(unsigned i=0;i<lib.count;i++)if(som_gear_slot(lib.asset[i].slot)){
        const SomMaterialKind *m=som_material_kind(lib.asset[i].made);char line[33],what[33];
        assert(m);used[m-som_material_kinds]++;
        som_load_piece_lines(&lib.asset[i],1u,14u,14u,what,line);assert(strlen(line)<=32u&&strstr(line,"Din ")&&strstr(what,"14/14"));
    }
    for(unsigned i=0;i<SOM_MATERIAL_KINDS;i++)assert(used[i]);
    const char *plate[]={"head.faceguard","neck.plate","shoulder.plate","top.plate","gloves.plated","legs.plated","boots.plated",NULL};
    const char *night[]={"head.wrap","neck.windscarf","cloak.mist","top.shadowsuit","gloves.wraps","legs.nightweave","boots.tabi",NULL};
    const char *mage[]={"face.lens","neck.crystal","cloak.greatscroll","top.elder","gloves.sealed","legs.hakama",NULL};
    const char *bare[]={NULL};
    const SomLoad p=worn(plate),n=worn(night),g=worn(mage),b=worn(bare);char line[33];
    const SomLoadEffect none=som_load_effect(&b,sword),ps=som_load_effect(&p,sword),pn=som_load_effect(&p,ninja),nn=som_load_effect(&n,ninja),ms=som_load_effect(&g,3);
    printf("plate: blow %d spell %d speed %d (ninja %d) ears %d; night: %d %d %d ears %d; mage: %d %d %d\n",ps.blow,ps.spell,ps.pace,pn.pace,ps.ears,nn.blow,nn.spell,nn.pace,nn.ears,ms.blow,ms.spell,ms.pace);
    assert(!none.blow&&!none.spell&&!none.pace&&none.ears==100);          /* who wears nothing found plays as before */
    assert(ps.blow>=18&&ps.blow<=25&&ps.pace==0&&ps.ears>=130);           /* plate protects, is loud, and a Swordsman carries it */
    assert(pn.pace<=-15&&pn.blow==ps.blow);                               /* a Ninja in plate is protected and slow */
    assert(nn.pace==6&&nn.ears<=85&&nn.blow<ps.blow/2);                   /* light clothes: fast, quiet, thin */
    assert(ms.spell>ms.blow&&ms.spell>=12&&ps.spell<5);
    /* better work: more armour, less weight, never another material's league */
    SomLookAsset a;memset(&a,0,sizeof(a));a.slot=SOM_LS_TOP;strcpy(a.made,"iron");
    a.rank=1;const SomLoad one=som_load_piece(&a);a.rank=4;const SomLoad four=som_load_piece(&a);
    strcpy(a.made,"linen");const SomLoad cloth=som_load_piece(&a);
    assert(four.armour>one.armour&&four.weight<one.weight&&four.armour<one.armour*3/2&&cloth.armour*2<one.armour);
    for(unsigned c=0;c<=SOM_DISCIPLINE_COUNT;c++){som_load_line(&p,c,line);assert(strlen(line)<=32u);}
    som_load_line(&b,0,line);assert(!strcmp(line,"  Plain clothes"));
}
/* One piece, one wearer. */
static void one_wearer(void){
    static SomFoundGear f,mine;static SomWardrobe w[3];SomAppearance a[3];
    memset(&f,0,sizeof(f));memset(w,0,sizeof(w));
    for(unsigned i=0;i<3u;i++)som_appearance_init(&a[i]);
    assert(som_found_add(&f,"top.plate")&&som_found_add(&f,"top.fieldvest"));
    som_look_id_set(a[0].item[SOM_LS_TOP].id,"top.plate");
    som_found_free(&f,a,w,0,&mine);assert(mine.n==2u);
    som_found_free(&f,a,w,1,&mine);assert(mine.n==1u&&som_found_has(&mine,"top.fieldvest"));
    som_dress_take(&a[0],&w[2].d[SOM_WD_NIGHT]);som_look_id_set(a[1].item[SOM_LS_TOP].id,"top.plate");   /* an old save */
    assert(som_gear_once(a,w)==2u&&a[0].item[SOM_LS_TOP].id[0]&&!a[1].item[SOM_LS_TOP].id[0]&&!som_gear_wears(&a[2],&w[2],"top.plate")&&!som_gear_once(a,w));
}
int main(void){
    one_wearer();
    assert(som_look_pack_parse(&lib,som_look_base)&&!lib.errors);
    what_it_does();
    unsigned gear=0,ranks[5]={0},slots[SOM_GEAR_SLOTS]={0};
    for(unsigned i=0;i<lib.count;i++){
        const SomLookAsset *a=&lib.asset[i];
        if(!som_gear_slot(a->slot))continue;
        gear++;ranks[a->rank]++;assert(a->bodies==7u);              /* whoever finds it can wear it */
        for(unsigned s=0;s<SOM_GEAR_SLOTS;s++)slots[s]+=som_gear_slots[s]==a->slot;
    }
    printf("%u pieces of gear: %u common, %u fine, %u rare, %u legendary\n",gear,ranks[1],ranks[2],ranks[3],ranks[4]);
    assert(gear>=130u&&ranks[1]&&ranks[2]&&ranks[3]&&ranks[4]);
    for(unsigned s=0;s<SOM_GEAR_SLOTS;s++)assert(slots[s]>=6u);
    assert(!som_gear_slot(SOM_LS_FRINGE)&&!som_gear_slot(SOM_LS_EYES)&&som_gear_slot(SOM_LS_FACE));
    /* no two things share a name: the menu shows names */
    for(unsigned i=0;i<lib.count;i++)for(unsigned k=i+1u;k<lib.count;k++)
        if(som_gear_slot(lib.asset[i].slot)&&lib.asset[i].slot==lib.asset[k].slot)assert(strcmp(lib.asset[i].name,lib.asset[k].name));
    /* every find is new, until there is nothing left; no find is a hairstyle; the better source finds the better thing */
    static SomFoundGear f,g;
    for(unsigned source=0;source<SOM_FIND_COUNT;source++){
        memset(&f,0,sizeof(f));unsigned n=0,sum=0;
        for(uint32_t seed=1;;seed++){
            const int i=som_find_pick(&lib,&f,source,seed*7919u);
            if(i<0)break;
            assert(som_gear_slot(lib.asset[i].slot)&&som_found_add(&f,lib.asset[i].id)&&!som_found_add(&f,lib.asset[i].id));
            if(n<20u)sum+=lib.asset[i].rank;
            n++;
        }
        assert(n==gear);printf("%s: the first twenty average rank %u.%u\n",som_find_names[source],sum/20u,sum%20u/2u);
        if(source==SOM_FIND_BOSS)assert(sum>=50u);
        if(source==SOM_FIND_KILL)assert(sum<=34u);
    }
    {unsigned some=0;for(uint32_t s=0;s<10000u;s++)some+=(unsigned)som_find_any(SOM_FIND_KILL,0,s*2654435761u);
     assert(some>450u&&some<750u);assert(som_find_any(SOM_FIND_KILL,SOM_FIND_DRY,1)&&som_find_any(SOM_FIND_GENERAL,0,1)&&som_find_any(SOM_FIND_BOSS,0,2));}
    /* the record: everything there is comes back; cut, it keeps whole names only */
    static char text[SOM_FOUND_TEXT];strcpy(text,"looks\nend\n");
    const size_t n0=strlen(text),n=som_found_format(&f,text,sizeof(text),n0);
    printf("everything found: %zu bytes\n",n-n0);assert(n&&n-n0<4096u);
    assert(som_found_parse(text,&g)&&g.n==f.n&&!memcmp(&f,&g,sizeof(f)));
    for(size_t cut=n0+8u;cut<n;cut+=29u){static char part[SOM_FOUND_TEXT];memcpy(part,text,cut);part[cut]=0;
        assert(som_found_parse(part,&g)&&g.n<=f.n);for(unsigned i=0;i<g.n;i++)assert(!strcmp(g.id[i],f.id[i]));}
    for(size_t cap=0;cap<n;cap+=31u){static char small[SOM_FOUND_TEXT];memcpy(small,text,n0+1u);if(cap>n0)assert(!som_found_format(&f,small,cap,n0));}
    memset(&g,0,sizeof(g));strcpy(text,"looks\nend\n");assert(som_found_format(&g,text,sizeof(text),n0)&&som_found_parse(text,&f)&&!f.n);
    /* a save from before: what is worn stays, outfits too */
    SomAppearance a[3],own;SomWardrobe w[3];memset(w,0,sizeof(w));
    for(unsigned i=0;i<3u;i++)som_appearance_init(&a[i]);
    som_look_id_set(a[0].item[SOM_LS_TOP].id,"top.gi");som_look_id_set(a[2].item[SOM_LS_FACE].id,"face.mask");som_look_id_set(a[1].item[SOM_LS_FRINGE].id,"fringe.veil");
    som_dress_take(&a[0],&w[0].d[SOM_WD_TOWN]);som_look_id_set(w[0].d[SOM_WD_TOWN].item[0].id,"head.hat");
    assert(!som_found_parse("looks\nend\n",&f));som_found_adopt(&f,a,w);
    assert(f.n==3u&&som_found_has(&f,"top.gi")&&som_found_has(&f,"face.mask")&&som_found_has(&f,"head.hat")&&!som_found_has(&f,"fringe.veil"));
    /* wearing: only what is found, then nothing again, both ways round */
    own=a[0];som_found_add(&f,"top.fieldvest");
    assert(som_gear_step(&lib,&f,&own,SOM_LS_TOP,0,1)&&!strcmp(own.item[SOM_LS_TOP].id,"top.fieldvest"));
    assert(som_gear_step(&lib,&f,&own,SOM_LS_TOP,0,1)&&!own.item[SOM_LS_TOP].id[0]);
    assert(som_gear_step(&lib,&f,&own,SOM_LS_TOP,0,-1)&&!strcmp(own.item[SOM_LS_TOP].id,"top.fieldvest"));
    assert(!som_gear_step(&lib,&f,&own,SOM_LS_CLOAK,0,1)&&!own.item[SOM_LS_CLOAK].id[0]);
    /* occasions: an outfit only when it differs; the face is always the same */
    {SomWardrobe v;memset(&v,0,sizeof(v));SomAppearance b=som_gear_look(&own,&v,SOM_WD_COMBAT);
     som_gear_look_back(&b,SOM_WD_COMBAT,&own,&v);assert(!v.d[SOM_WD_COMBAT].set);
     som_look_id_set(b.item[SOM_LS_CLOAK].id,"cloak.dusk");som_look_id_set(b.item[SOM_LS_FACE].id,"face.fox");
     som_gear_look_back(&b,SOM_WD_COMBAT,&own,&v);
     assert(v.d[SOM_WD_COMBAT].set&&!own.item[SOM_LS_CLOAK].id[0]&&!strcmp(own.item[SOM_LS_FACE].id,"face.fox"));
     b=som_gear_look(&own,&v,SOM_WD_COMBAT);assert(!strcmp(b.item[SOM_LS_CLOAK].id,"cloak.dusk")&&!strcmp(b.item[SOM_LS_TOP].id,"top.fieldvest"));
     som_gear_strip(&b);assert(!b.item[SOM_LS_CLOAK].id[0]&&!b.item[SOM_LS_FACE].id[0]);}
    /* the menu: every line fits, for every thing there is */
    memset(&f,0,sizeof(f));for(unsigned i=0;i<lib.count;i++)if(som_gear_slot(lib.asset[i].slot))som_found_add(&f,lib.asset[i].id);
    for(unsigned pass=0;pass<2u;pass++)for(unsigned i=0;i<lib.count;i++){
        SomAppearance b;som_appearance_init(&b);unsigned row=0;
        for(unsigned s=0;s<SOM_GEAR_SLOTS;s++)if(som_gear_slots[s]==lib.asset[i].slot)row=s+1u;
        if(row&&pass){som_look_id_set(b.item[lib.asset[i].slot].id,lib.asset[i].id);b.item[lib.asset[i].slot].side=1;}
        for(unsigned line=1;line<SOM_WEAR_LINES;line++){char out[33];assert(som_wear_line(&lib,&f,&f,&b,i%3u,i%SOM_WD_COUNT,row,line,out)&&strlen(out)<=32u);
            if(row&&pass&&line==3u+SOM_WEAR_ROWS)assert(strstr(out,lib.asset[i].name)&&strrchr(out,'/'));       /* its whole name */
            if(line>=2u&&line<2u+SOM_WEAR_ROWS)assert(strlen(out)<=26u&&(out[0]=='>')==(line-2u==row));}        /* beside the doll */
    }
    puts("PASS: found gear");
    return 0;
}
