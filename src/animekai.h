#define ANIMEKAI_SITE "https://animekai.be"
#define ANIMEKAI_WATCH ANIMEKAI_SITE "/watch/"

static int animekai_slug(const char *slug){
    return *slug&&strlen(slug)<=64&&strspn(slug,"abcdefghijklmnopqrstuvwxyz0123456789-")==strlen(slug);
}

static int animekai_list(int page,const char *query){
    char url[512]=ANIMEKAI_SITE "/";
    if(*query){
        char *escaped=curl_easy_escape(NULL,query,0);
        if(!escaped)return -1;
        snprintf(url,sizeof(url),ANIMEKAI_SITE "/browse?keyword=%s",escaped);
        curl_free(escaped);
    }
    char *html=kiss_fetch(url);
    if(!html)return -1;
    const char *card=strstr(html,*query?"class=\"aitem-wrapper regular\"":"id=\"latest-updates-body\"");
    const char *end=card?strstr(card,*query?"<footer":"</section>"):NULL;
    if(!end){free(html);return -1;}
    while((card=strstr(card,"<div class=\"aitem\""))&&card<end){
        const char *next=strstr(card+1,"<div class=\"aitem\"");
        const char *limit=next&&next<end?next:end;
        const char *name=strstr(card,"<a class=\"title\"");
        char title[80],href[512];
        if(name&&name<limit&&kiss_attr(name,"href",href,sizeof(href))&&
           !strncmp(href,ANIMEKAI_WATCH,sizeof(ANIMEKAI_WATCH)-1)&&animekai_slug(href+sizeof(ANIMEKAI_WATCH)-1)&&
           kiss_attr(name,"title",title,sizeof(title))&&*title&&total++>=(page-1)*PAGE_SIZE&&used<PAGE_SIZE){
            Entry *entry=&entries[used++];
            strcpy(entry->title,title);
            strcpy(entry->kind,"animekai");
            strcpy(entry->meta,"ANIMEKAI / EPISODES");
            strcpy(entry->url,href+sizeof(ANIMEKAI_WATCH)-1);
            const char *img=strstr(card,"<img ");
            if(img&&img<name)kiss_attr(img,"src",entry->poster,sizeof(entry->poster));
        }
        card=limit;
    }
    free(html);
    return 0;
}

static int animekai_source(const char *slug,int episode,const char *server){
    if(!animekai_slug(slug))return -1;
    char url[160],referer[160];
    snprintf(url,sizeof(url),ANIMEKAI_WATCH "%.64s/ep/%d/sources",slug,episode);
    snprintf(referer,sizeof(referer),ANIMEKAI_WATCH "%.64s/ep-%d",slug,episode);
    json_object *root=nineanime_json(url);
    if(!root)return -1;
    if(number(field(root,"episode"),"number")!=episode){json_object_put(root);return -1;}
    json_object *sources=field(root,"sources");
    const char *types[]={"sub","dub"};
    for(int i=0;i<2;i++){
        if(*server&&strcasecmp(server,types[i]))continue;
        json_object *items=field(sources,types[i]);
        if(!items||!json_object_is_type(items,json_type_array))continue;
        for(size_t j=0;j<(size_t)json_object_array_length(items);j++)
            if(anime_embed(string(json_object_array_get_idx(items,j),"source_url"),referer,0,episode,types[i],server))break;
    }
    json_object_put(root);
    total=used;
    return used?0:-1;
}
