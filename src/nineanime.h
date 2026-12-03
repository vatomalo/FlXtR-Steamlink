#define NINEANIME_SITE "https://9anime.or.at"

static int nineanime_list(int page,const char *query){
    char url[512]=NINEANIME_SITE "/filter?sort=recentlyUpdated";
    if(*query){
        char *escaped=curl_easy_escape(NULL,query,0);
        if(!escaped)return -1;
        snprintf(url,sizeof(url),NINEANIME_SITE "/?s=%s",escaped);
        curl_free(escaped);
    }
    char *html=kiss_fetch(url);
    if(!html)return -1;
    const char *card=strstr(html,"class=\"film_list-wrap\"");
    const char *end=card?strstr(card,"</section>"):NULL;
    if(!end){free(html);return -1;}
    while((card=strstr(card,"<div class=\"flw-item "))&&card<end){
        const char *next=strstr(card+1,"<div class=\"flw-item ");
        const char *limit=next&&next<end?next:end;
        const char *name=strstr(card,"<h3 class=\"film-name\"><a ");
        if(name)name+=sizeof("<h3 class=\"film-name\">")-1;
        char id[32],title[80],href[512];
        if(name&&name<limit&&kiss_attr(card,"data-id",id,sizeof(id))&&positive(id,0)>0&&
           kiss_attr(name,"href",href,sizeof(href))&&!strncmp(href,NINEANIME_SITE "/anime/",sizeof(NINEANIME_SITE "/anime/")-1)&&
           kiss_attr(name,"title",title,sizeof(title))&&*title&&total++>=(page-1)*PAGE_SIZE&&used<PAGE_SIZE){
            Entry *entry=&entries[used++];
            entry->id=positive(id,0);
            strcpy(entry->title,title);
            strcpy(entry->kind,"nineanime");
            strcpy(entry->meta,"9ANIME / EPISODES");
            const char *img=strstr(card,"<img ");
            if(img&&img<name)kiss_attr(img,"src",entry->poster,sizeof(entry->poster));
        }
        card=limit;
    }
    free(html);
    return 0;
}

static json_object *nineanime_json(const char *url){
    char *body=kiss_fetch(url);
    if(!body)return NULL;
    json_object *root=json_tokener_parse(body);
    free(body);
    return root;
}

static int nineanime_episodes(int id,int page){
    char url[160];
    snprintf(url,sizeof(url),NINEANIME_SITE "/wp-json/9animetv/v1/episodes/%d?active=0",id);
    json_object *root=nineanime_json(url);
    if(!root)return -1;
    const char *html=string(root,"pages");
    const char *tag=html;
    while((tag=strstr(tag,"<a "))){
        char cls[128],id_text[32],number_text[32];
        int id_value,episode;
        if(kiss_attr(tag,"class",cls,sizeof(cls))&&strstr(cls,"ep-item")&&
           kiss_attr(tag,"data-id",id_text,sizeof(id_text))&&(id_value=positive(id_text,0))>0&&
           kiss_attr(tag,"data-number",number_text,sizeof(number_text))&&(episode=positive(number_text,1))>=0&&
           total++>=(page-1)*PAGE_SIZE&&used<PAGE_SIZE){
            Entry *entry=&entries[used++];
            entry->id=id_value;
            entry->episode=episode;
            snprintf(entry->title,sizeof(entry->title),"EPISODE %d",episode);
            strcpy(entry->kind,"nine-episode");
            strcpy(entry->meta,"9ANIME / AUTOMATIC SOURCE");
        }
        tag+=3;
    }
    json_object_put(root);
    return 0;
}

static int anime_embed(const char *embed,const char *referer,int id,int episode,const char *type,const char *server){
    if(strncmp(embed,"https://megaplay.buzz/",22)||strpbrk(embed,"\r\n\t"))return 0;
    if(!*server){
        for(int i=0;i<used;i++)if(!strcasecmp(entries[i].title,type))return 0;
        Entry *entry=&entries[used++];
        strcpy(entry->title,!strcmp(type,"sub")?"SUB":"DUB");
        strcpy(entry->kind,"server");
        entry->id=id;
        entry->episode=episode;
        return 0;
    }
    Buffer body={NULL,0,2*1024*1024};
    Entry *entry=&entries[0];
    subtitle_catalog_count=0;
    int resolved=!fetch_referred(embed,&body,referer)&&body.data&&
        mega_source(body.data,embed,entry->url,sizeof(entry->url),entry->subs_eng,entry->subs_nor,entry->subs_spa);
    free(body.data);
    if(!resolved){memset(entry,0,sizeof(*entry));return 0;}
    subtitle_catalog_write(entry->url);
    strcpy(entry->title,"AUTO");
    strcpy(entry->kind,"source");
    strcpy(entry->meta,"MEGAPLAY");
    entry->id=id;
    entry->episode=episode;
    used=1;
    return 1;
}

static int nineanime_source(int id,int episode,const char *server){
    char url[160];
    snprintf(url,sizeof(url),NINEANIME_SITE "/ajax/episode/servers?id=%d",id);
    json_object *root=nineanime_json(url);
    if(!root)return -1;
    const char *tag=string(root,"html");
    while((tag=strstr(tag,"<div class=\"item server-item\""))){
        char type[16],encoded[2048];
        unsigned char embed[2053];
        int size;
        if(kiss_attr(tag,"data-type",type,sizeof(type))&&(!strcmp(type,"sub")||!strcmp(type,"dub"))&&
           (!*server||!strcasecmp(server,type))&&kiss_attr(tag,"data-embed",encoded,sizeof(encoded))&&
           (size=mega_decode(encoded,embed,sizeof(embed)))>0){
            embed[size]=0;
            if(!memchr(embed,0,(size_t)size)&&!strpbrk((char*)embed,"\r\n\t")&&
               !strncmp((char*)embed,"https://megaplay.buzz/",22)){
                if(anime_embed((char*)embed,NINEANIME_SITE "/",id,episode,type,server))break;
            }
        }
        tag++;
    }
    json_object_put(root);
    total=used;
    return used?0:-1;
}
