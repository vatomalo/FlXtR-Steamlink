/* The rigdb mode of som_anatomy_tool.c: assets/som_rig/poses.txt (sockets set
 * by hand, no game art) and the player's ROM -> src/som_rig_db.h. The ROM only
 * says how each pose is drawn: from that the body's other sockets are measured
 * and the hashes that name its four flips are made. The header holds numbers,
 * no pixels. Fails when a picture the game can show has no checked pose. */
typedef struct { int weapon,frame;uint16_t families;uint8_t arms;int arm_frame[8]; } PoseUse;
static const char *const rp_names[SOM_RP_COUNT]={"skull","neck","chin","eyel","eyer","pelvis","shl","shr","handl","handr","grip","ground"};

static void pose_uses(SomArtRom *g,PoseUse use[256]){
    for(int i=0;i<256;i++){memset(&use[i],0,sizeof(use[i]));use[i].weapon=-1;for(int w=0;w<8;w++)use[i].arm_frame[w]=-1;}
    for(int weapon=0;weapon<8;weapon++)for(int attack=0;attack<2;attack++)for(unsigned code=0;code<(attack?40u:0x36u);code++)for(unsigned dir=0;dir<3u;dir++){
        SomArtStep st[256];g->bad=0;
        const unsigned n=som_art_script(g,attack?som_art_attacks(weapon):SOM_ART_POSES,code,dir,st);
        if(g->bad)continue;
        const unsigned base=som_art_16(g,0x10FFD0u+2u*(unsigned)weapon);
        for(unsigned s=0;s<n;s++){
            const unsigned desc=som_art_w(g,0xD1,base+2u*st[s].frame);PoseUse *u=&use[desc>>8];
            if(u->weapon<0){u->weapon=weapon;u->frame=st[s].frame;}
            u->families|=(uint16_t)(1u<<family_of(attack,code));
            if(attack)u->arm_frame[weapon]=st[s].frame;
        }
    }
    /* the frames no animation names but the story shows (climbing, carrying, the sword in the stone);
     * 56, 57 and 203 are pieces of other pictures, no hero */
    for(int weapon=0;weapon<8;weapon++){
        const unsigned base=som_art_16(g,0x10FFD0u+2u*(unsigned)weapon);
        for(int frame=0;frame<256;frame++){
            const unsigned id=som_art_w(g,0xD1,base+2u*(unsigned)frame)>>8;
            if(use[id].weapon<0&&id!=56u&&id!=57u&&id!=203u){use[id].weapon=weapon;use[id].frame=frame;}
        }
    }
    g->bad=0;
}
/* The pose as its list draws it, its first drawn column and row at 0, 0. */
static int pose_picture(SomArtRom *g,unsigned who,const PoseUse *u,uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],int *w,int *h,int *dx,int *dy){
    const unsigned base=som_art_16(g,0x10FFD0u+2u*(unsigned)u->weapon),desc=som_art_w(g,0xD1,base+2u*(unsigned)u->frame);
    SomArtPiece p[20];uint8_t raw[SOM_RIG_BOX][SOM_RIG_BOX];int l0,t0,l=99,t=99,r=-1,b=-1;
    g->bad=0;
    if(!som_rig_canvas(g,p,som_art_pieces(g,who,u->weapon,(unsigned)u->frame,(desc&0xC0u)>>1,p),raw,&l0,&t0))return 0;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(raw[y][x]){if(x<l)l=x;if(x>r)r=x;if(y<t)t=y;b=y;}
    if(r<0)return 0;
    memset(img,0,SOM_RIG_BOX*SOM_RIG_BOX);
    for(int y=t;y<=b;y++)for(int x=l;x<=r;x++)img[y-t][x-l]=raw[y][x];
    *w=r-l+1;*h=b-t+1;*dx=l0+l;*dy=t0+t;
    return 1;
}
static void flip_picture(const uint8_t a[SOM_RIG_BOX][SOM_RIG_BOX],int w,int h,unsigned flips,uint8_t o[SOM_RIG_BOX][SOM_RIG_BOX]){
    memset(o,0,SOM_RIG_BOX*SOM_RIG_BOX);
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)o[flips&2u?h-1-y:y][flips&1u?w-1-x:x]=a[y][x];
}
/* The arm pixel nearest to the weapon as the game places it in this pose. */
static int pose_grip(SomArtRom *g,const PoseUse *u,int dx,int dy,const SomRigParts *q,unsigned back,const SomFrameRig *r,SomAnatomyPoint *out){
    int best=99*4096;
    for(int weapon=0;weapon<8;weapon++){
        if(u->arm_frame[weapon]<0)continue;
        const unsigned f=(unsigned)u->arm_frame[weapon],row=9u*(unsigned)weapon;
        const unsigned base=som_art_16(g,0x10FFD0u+2u*(unsigned)weapon),desc=som_art_w(g,0xD1,base+2u*f);
        SomArtPiece p[20];static uint8_t tiles[2048],art[96*96];memset(art,0,sizeof(art));g->bad=0;
        const unsigned n=som_art_weapon_pieces(g,row,f,(desc&0xC0u)>>1,p);
        if(!n||g->bad){g->bad=0;continue;}
        som_art_weapon_tiles(g,row,tiles);
        if(!som_art_render(g,p,n,art,96,24-dx,24-dy,tiles,0)){g->bad=0;continue;}
        for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
            const SomAnatomyPoint a=som_rig_turn((SomAnatomyPoint){(int16_t)x,(int16_t)y},(4u-back)&3u,SOM_RIG_BOX);
            if(q->at[a.y][a.x]!=SOM_PT_ARM)continue;
            for(int j=-4;j<=4;j++)for(int i=-4;i<=4;i++){
                /* of the pixels the weapon touches, the one nearest to a hand */
                const int hl=abs(x-r->hand_l.x)+abs(y-r->hand_l.y),hr=abs(x-r->hand_r.x)+abs(y-r->hand_r.y);
                const int d=((i<0?-i:i)+(j<0?-j:j))*4096+(hl<hr?hl:hr);
                if(d<best&&art[(y+24+j)*96+x+24+i]){best=d;*out=(SomAnatomyPoint){(int16_t)x,(int16_t)y};}
            }
        }
    }
    g->bad=0;
    return best<6*4096;
}
static int key_order(const void *a,const void *b){
    const uint64_t x=((const SomRigPoseKey*)a)->key,y=((const SomRigPoseKey*)b)->key;return x<y?-1:x>y;
}
static int make_rig_db(SomArtRom *g,const char *from,const char *to){
    static PoseUse use[256];static SomRigPose out[3*256];static SomRigPoseKey keys[4*3*256];
    unsigned n=0,nk=0;int bad=0,line_no=0;char line[512];
    FILE *f=fopen(from,"r");if(!f){perror(from);return 1;}
    pose_uses(g,use);
    static uint8_t have[3][256];
    while(fgets(line,sizeof(line),f)){
        line_no++;
        if(line[0]=='#'||line[0]=='\n')continue;
        char hero[16],view;unsigned id;int at=0;
        if(sscanf(line,"%15s %u %c%n",hero,&id,&view,&at)!=3||id>255u){fprintf(stderr,"%s:%d: not a pose\n",from,line_no);bad++;continue;}
        unsigned who=0;while(who<3u&&strcmp(hero,hero_names[who]))who++;
        const char *vv=strchr("BFRL",view);
        if(who>2u||!vv||use[id].weapon<0||have[who][id]){fprintf(stderr,"%s:%d: no such pose, or twice\n",from,line_no);bad++;continue;}
        SomRigPose p;memset(&p,0,sizeof(p));
        uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];int w,h,dx,dy;
        if(!pose_picture(g,who,&use[id],img,&w,&h,&dx,&dy)){fprintf(stderr,"%s:%d: the ROM does not draw it\n",from,line_no);bad++;continue;}
        have[who][id]=1;
        p.who=(uint8_t)who;p.pose=(uint8_t)id;p.view=(uint8_t)(vv-"BFRL");p.w=(uint8_t)w;p.h=(uint8_t)h;p.families=use[id].families;
        p.behind[0]=p.arm[0]=1;p.torso=9;
        for(char *t=strtok(line+at," \t\n");t;t=strtok(NULL," \t\n")){
            if(!strcmp(t,"hidden")){p.flags|=SOM_RIG_HIDDEN;continue;}
            if(!strcmp(t,"hand")){p.flags|=SOM_RIG_BY_HAND;continue;}
            if(!strcmp(t,"seen"))continue;
            char *v=strtok(NULL," \t\n");double x=0;int a=0,b=0,c=0,d=0;unsigned k=0;
            while(k<SOM_RP_COUNT&&strcmp(t,rp_names[k]))k++;
            if(v&&k<SOM_RP_COUNT&&sscanf(v,"%lf,%d",&x,&a)==2&&x>-60&&x<63&&a>-60&&a<100){p.x2[k]=(int8_t)(2*x+(x<0?-.5:.5));p.y[k]=(int8_t)a;p.by_hand|=(uint16_t)(1u<<k);}
            else if(v&&!strcmp(t,"turn")&&sscanf(v,"%d",&a)==1)p.turn=(uint8_t)(a&3);
            else if(v&&!strcmp(t,"torso")&&sscanf(v,"%d",&a)==1)p.torso=(uint8_t)(a&3);
            else if(v&&(!strcmp(t,"behind")||!strcmp(t,"arm"))&&sscanf(v,"%d,%d,%d,%d",&a,&b,&c,&d)==4){
                uint8_t *q=*t=='b'?p.behind:p.arm;q[0]=(uint8_t)a;q[1]=(uint8_t)b;q[2]=(uint8_t)c;q[3]=(uint8_t)d;}
            else{fprintf(stderr,"%s:%d: %s?\n",from,line_no,t);bad++;break;}
        }
        if((p.by_hand&3u)!=3u){fprintf(stderr,"%s:%d: a pose needs skull and neck\n",from,line_no);bad++;continue;}
        /* the rest from the picture, with this head and neck */
        const uint16_t set=p.by_hand;
        SomFrameRig r;som_rig_of_pose(&p,0,0,0,&r);
        r.pelvis=r.neck;
        if(p.torso>3u)p.torso=p.turn;
        r.torso=p.torso;
        som_rig_body((const uint8_t(*)[SOM_RIG_BOX])img,who,&r);
        r.chin=(SomAnatomyPoint){r.neck.x,(int16_t)(r.neck.y-1)};
        static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts q;SomFrameRig hr=r;
        som_rig_turn_image(&img[0][0],&up[0][0],SOM_RIG_BOX,r.orient);som_rig_turn_rig(&hr,r.orient);
        som_rig_parts((const uint8_t(*)[SOM_RIG_BOX])up,who,&hr,&q);
        SomAnatomyPoint grip;if(pose_grip(g,&use[id],dx,dy,&q,r.orient,&r,&grip))r.grip=grip;
        /* eyes: the outermost whites of the face */
        int el=99,er=-1,ly=0,ry=0;
        for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(q.at[y][x]==SOM_PT_FACE&&up[y][x]==15u){if(x<el){el=x;ly=y;}if(x>er){er=x;ry=y;}}
        SomFrameRig eyes=hr;
        if(er>=0){p.flags|=SOM_RIG_EYES;eyes.shoulder_l=(SomAnatomyPoint){(int16_t)el,(int16_t)ly};eyes.shoulder_r=(SomAnatomyPoint){(int16_t)er,(int16_t)ry};}
        else{const int d=p.view==SOM_RIG_FRONT?3:0;eyes.shoulder_l=(SomAnatomyPoint){(int16_t)(hr.skull.x-d),hr.skull.y};eyes.shoulder_r=(SomAnatomyPoint){(int16_t)(hr.skull.x+d),hr.skull.y};}
        som_rig_unturn(&eyes);
        const SomAnatomyPoint got[SOM_RP_COUNT]={r.skull,r.neck,r.chin,eyes.shoulder_l,eyes.shoulder_r,r.pelvis,r.shoulder_l,r.shoulder_r,r.hand_l,r.hand_r,r.grip,r.ground};
        for(unsigned k=0;k<SOM_RP_COUNT;k++)if(!(set>>k&1u)){p.x2[k]=(int8_t)(2*got[k].x);p.y[k]=(int8_t)got[k].y;}
        if(!(set>>SOM_RP_CHIN&1u)){p.x2[SOM_RP_CHIN]=p.x2[SOM_RP_NECK];}
        for(unsigned fl=0;fl<4u;fl++){
            uint8_t o[SOM_RIG_BOX][SOM_RIG_BOX];int l,t;flip_picture((const uint8_t(*)[SOM_RIG_BOX])img,w,h,fl,o);
            keys[nk++]=(SomRigPoseKey){som_rig_pose_key((const uint8_t(*)[SOM_RIG_BOX])o,who,&l,&t),(uint16_t)n,(uint8_t)fl};
        }
        out[n++]=p;
    }
    fclose(f);
    for(unsigned who=0;who<3u;who++)for(unsigned id=0;id<256u;id++)if(use[id].weapon>=0&&!have[who][id]){
        uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];int a,b,c,d;
        if(pose_picture(g,who,&use[id],img,&a,&b,&c,&d)){fprintf(stderr,"%s pose %u: the game shows it, nobody checked it\n",hero_names[who],id);bad++;}
    }
    qsort(keys,nk,sizeof(keys[0]),key_order);
    unsigned kept=0,same=0;
    for(unsigned i=0;i<nk;i++){                                       /* one picture under two names: they must agree */
        if(kept&&keys[kept-1u].key==keys[i].key){
            const SomRigPoseKey a=keys[kept-1u],b=keys[i];SomFrameRig x,y;same++;
            som_rig_of_pose(&out[a.pose],a.flips,0,0,&x);som_rig_of_pose(&out[b.pose],b.flips,0,0,&y);
            const int off=abs(x.skull2-y.skull2)+2*abs(x.skull.y-y.skull.y)+abs(x.neck2-y.neck2)+2*abs(x.neck.y-y.neck.y);
            if(off>4||x.view!=y.view||x.orient!=y.orient){fprintf(stderr,"%s pose %u flip %u and pose %u flip %u are one picture with two rigs (off by %d half pixels, view %u %u, turn %u %u)\n",
                    hero_names[out[a.pose].who],out[a.pose].pose,a.flips,out[b.pose].pose,b.flips,off,x.view,y.view,x.orient,y.orient);bad++;}
            continue;
        }
        keys[kept++]=keys[i];
    }
    if(bad){fprintf(stderr,"%d faults: %s not written\n",bad,to);return 1;}
    f=fopen(to,"w");if(!f){perror(to);return 1;}
    fprintf(f,"/* Made by scripts/som-rig.py from assets/som_rig/poses.txt; do not edit. Socket\n * positions and picture hashes only. {who,pose,view,turn,torso,flags,w,h,{x in\n"
              " * halves of SOM_RP_*},{y},{behind},{arm},families,set by hand} */\n#define SOM_RIG_POSES %uu\nstatic const SomRigPose som_rig_poses[SOM_RIG_POSES]={\n",n);
    for(unsigned i=0;i<n;i++){
        const SomRigPose *p=&out[i];
        fprintf(f,"{%u,%u,%u,%u,%u,%u,%u,%u,{",p->who,p->pose,p->view,p->turn,p->torso,p->flags,p->w,p->h);
        for(unsigned k=0;k<SOM_RP_COUNT;k++)fprintf(f,"%s%d",k?",":"",p->x2[k]);
        fprintf(f,"},{");for(unsigned k=0;k<SOM_RP_COUNT;k++)fprintf(f,"%s%d",k?",":"",p->y[k]);
        fprintf(f,"},{%u,%u,%u,%u},{%u,%u,%u,%u},0x%x,0x%x},\n",p->behind[0],p->behind[1],p->behind[2],p->behind[3],p->arm[0],p->arm[1],p->arm[2],p->arm[3],p->families,p->by_hand);
    }
    fprintf(f,"};\n#define SOM_RIG_POSE_KEYS %uu\nstatic const SomRigPoseKey som_rig_pose_keys[SOM_RIG_POSE_KEYS]={\n",kept);
    for(unsigned i=0;i<kept;i++)fprintf(f,"{0x%016llxull,%u,%u}%s",(unsigned long long)keys[i].key,keys[i].pose,keys[i].flips,i%3u==2u?",\n":",");
    /* the middle neck of each family's upright poses, for a picture nobody checked */
    fprintf(f,"\n};\nstatic const int8_t som_rig_family_neck[3][SOM_ANIM_FAMILY_COUNT][4][2]={\n");
    for(unsigned who=0;who<3u;who++){
        fprintf(f,"{");
        for(unsigned fam=0;fam<SOM_ANIM_FAMILY_COUNT;fam++){
            fprintf(f,"{");
            for(unsigned v=0;v<4u;v++){
                int hx[128]={0},hy[64]={0},c=0,mx=0,my=0;
                for(unsigned i=0;i<n;i++){
                    const SomRigPose *p=&out[i];const int mirror=p->view<2u?0:p->view!=v;
                    if(p->who!=who||p->turn||(p->flags&SOM_RIG_HIDDEN)||!(p->families>>fam&1u)||(v<2u?p->view!=v:p->view<2u))continue;
                    const int x=(p->x2[1]-p->x2[0])*(mirror?-1:1),y=p->y[1]-p->y[0];
                    if(x<-60||x>60||y<0||y>60)continue;
                    hx[x+64]++;hy[y]++;c++;
                }
                for(int a=0,s=0;a<128;a++){s+=hx[a];if(2*s>=c&&c){mx=a-64;break;}}
                for(int a=0,s=0;a<64;a++){s+=hy[a];if(2*s>=c&&c){my=a;break;}}
                fprintf(f,"{%d,%d}%s",c?mx:0,c?my:0,v<3u?",":"");
            }
            fprintf(f,"}%s",fam+1u<SOM_ANIM_FAMILY_COUNT?",":"");
        }
        fprintf(f,"},\n");
    }
    fprintf(f,"};\n");
    if(fclose(f)){perror(to);return 1;}
    printf("%s: %u poses, %u pictures (%u shared), torso turned in",to,n,kept,same);
    for(unsigned i=0;i<n;i++)if(out[i].torso)printf(" %c%u:%u/%u",hero_names[out[i].who][0],out[i].pose,out[i].turn,out[i].torso);
    printf("\n");
    return 0;
}
