/* Source names belong to the existing KissAnime episode's server list. */
static const char *const anime_alternative_names[]={"9ANIME","ANIMEKAI","HIANIME"};

static int anime_episode_sources(int id,int episode){
    if(episode>0){
        kiss_source(id,episode,"");
        for(size_t i=0;i<sizeof(anime_alternative_names)/sizeof(anime_alternative_names[0]);i++){
            Entry *entry=&entries[used++];
            strcpy(entry->title,anime_alternative_names[i]);
            strcpy(entry->kind,"server");
            entry->id=id;
            entry->episode=episode;
        }
        total=used;
        return 0;
    }
    return kiss_source(id,episode,"");
}

static int anime_series_title(int id,int episode,char *title,size_t capacity){
    char url[128],label[256],suffix[32];
    snprintf(url,sizeof(url),KISS "/?p=%d",id);
    snprintf(suffix,sizeof(suffix)," Episode %d",episode);
    char *html=kiss_fetch(url);
    if(!html)return 0;
    const char *tag=html;
    int found=0;
    while((tag=strstr(tag,"<meta"))){
        char property[32];
        if(kiss_attr(tag,"property",property,sizeof(property))&&!strcmp(property,"og:title")&&
           kiss_attr(tag,"content",label,sizeof(label))){
            char *match=strcasestr(label,suffix);
            if(match&&match>label&&(size_t)(match-label)<capacity&&
               (!match[strlen(suffix)]||isspace((unsigned char)match[strlen(suffix)]))){
                *match=0;
                strcpy(title,label);
                found=1;
            }
            break;
        }
        tag+=5;
    }
    free(html);
    return found;
}

static void anime_title_key(const char *title,char *key,size_t capacity){
    size_t n=0;
    while(*title&&n+1<capacity){
        unsigned char c=(unsigned char)*title++;
        if(isalnum(c)||c>=128)key[n++]=(char)tolower(c);
    }
    key[n]=0;
}

static int anime_alternative(int id,int episode,const char *server){
    int provider=-1;
    for(size_t i=0;i<sizeof(anime_alternative_names)/sizeof(anime_alternative_names[0]);i++)
        if(!strcmp(server,anime_alternative_names[i]))provider=(int)i;
    if(provider<0)return kiss_source(id,episode,server);
    char title[65],wanted[80];
    if(episode<=0||!anime_series_title(id,episode,title,sizeof(title))){
        fprintf(stderr,"%s: cannot establish the original series title\n",server);
        return -1;
    }
    anime_title_key(title,wanted,sizeof(wanted));
    if(!*wanted)return -1;
    int (*const search[])(int,const char *)={nineanime_list,animekai_list,hianime_list};
    int matches=0,series_id=0;
    char slug[201]="";
    /* Check every result page in the returned search results for ambiguity. */
    int pages=1;
    for(int page=1;page<=pages;page++){
        used=total=0;
        memset(entries,0,sizeof(entries));
        if(search[provider](page,title))return -1;
        pages=(total+PAGE_SIZE-1)/PAGE_SIZE;
        for(int i=0;i<used;i++){
            char key[80];
            anime_title_key(entries[i].title,key,sizeof(key));
            if(strcmp(key,wanted))continue;
            matches++;
            series_id=entries[i].id;
            snprintf(slug,sizeof(slug),"%.200s",entries[i].url);
        }
    }
    used=total=0;
    memset(entries,0,sizeof(entries));
    if(matches!=1){
        fprintf(stderr,"%s: expected one exact series match, found %d\n",server,matches);
        return -1;
    }
    int rc=-1;
    if(provider==0){
        int remote_id=nineanime_episode_id(series_id,episode);
        if(remote_id>0)rc=nineanime_source(remote_id,episode,"SUB");
    }else if(provider==1){
        rc=animekai_source(slug,episode,"SUB");
    }else{
        char episode_slug[201];
        if(hianime_episode_slug(slug,episode,episode_slug,sizeof(episode_slug)))
            rc=hianime_source(episode_slug,id,episode,"SUB");
    }
    if(rc){fprintf(stderr,"%s: no supported subtitled source for episode %d\n",server,episode);return rc;}
    entries[0].id=id;
    return 0;
}
