#define HIANIME_SITE "https://hianimes.se"
#define HIANIME_API "https://animehot.cc/api"
#define ZOKO_SITE "https://zokoanime.video"

static json_object *hianime_object(const char *route,const char *slug){
    if(!*slug||strlen(slug)>200)return NULL;
    char *escaped=curl_easy_escape(NULL,slug,0);
    if(!escaped)return NULL;
    char url[768];
    snprintf(url,sizeof(url),HIANIME_API "/%s/%s",route,escaped);
    curl_free(escaped);
    return nineanime_json(url);
}

static const char *hianime_slug(json_object *item){
    const char *slug=string(item,"slug");
    if(*slug)return slug;
    json_object *slugs=field(item,"slugs");
    json_object *first=slugs&&json_object_is_type(slugs,json_type_array)?json_object_array_get_idx(slugs,0):NULL;
    return first&&json_object_is_type(first,json_type_string)?json_object_get_string(first):"";
}

static int hianime_list(int page,const char *query){
    json_object *root;
    if(*query){
        json_object *request=json_object_new_object();
        if(!request)return -1;
        json_object_object_add(request,"title",json_object_new_string(query));
        Buffer response={NULL,0,2*1024*1024};
        int rc=fetch_request(HIANIME_API "/search",&response,HIANIME_SITE "/",json_object_to_json_string(request));
        json_object_put(request);
        root=rc||!response.data?NULL:json_tokener_parse(response.data);
        free(response.data);
    }else{
        char url[160];
        snprintf(url,sizeof(url),HIANIME_API "/animelist?page=%d&limit=%d",page,PAGE_SIZE);
        root=nineanime_json(url);
    }
    if(!root)return -1;
    json_object *items=*query?root:field(root,"animes");
    int n=items&&json_object_is_type(items,json_type_array)?(int)json_object_array_length(items):0;
    total=*query?n:number(field(root,"meta"),"total");
    for(int i=*query?(page-1)*PAGE_SIZE:0;i<n&&used<PAGE_SIZE;i++){
        json_object *item=json_object_array_get_idx(items,i);
        const char *slug=hianime_slug(item),*title=string(item,"title");
        if(!*slug||strlen(slug)>200||!*title||strpbrk(slug,"\r\n\t"))continue;
        Entry *e=&entries[used++];
        e->id=number(item,"mal_id");
        snprintf(e->title,sizeof(e->title),"%s",title);
        snprintf(e->poster,sizeof(e->poster),"%s",string(item,"image"));
        strcpy(e->kind,"hianime");
        strcpy(e->meta,"HIANIME / EPISODES");
        strcpy(e->url,slug);
    }
    json_object_put(root);
    return 0;
}

static int hianime_episodes(const char *slug,int id,int page){
    json_object *root=hianime_object("anime",slug);
    if(!root)return -1;
    const char *key=string(field(root,"anime"),"_id");
    char url[192];
    int start=(page-1)*PAGE_SIZE+1;
    int valid=strlen(key)==24&&strspn(key,"0123456789abcdef")==24;
    snprintf(url,sizeof(url),HIANIME_API "/episodes/%.24s?start=%d&end=%d",key,start,start+PAGE_SIZE-1);
    json_object_put(root);
    if(!valid||(root=nineanime_json(url))==NULL)return -1;
    json_object *items=field(root,"episodes");
    total=number(root,"total");
    if(items&&json_object_is_type(items,json_type_array))
        for(size_t i=0;i<(size_t)json_object_array_length(items)&&used<PAGE_SIZE;i++){
            json_object *item=json_object_array_get_idx(items,i);
            const char *episode_slug=hianime_slug(item);
            int num=number(item,"episodeNumber");
            if(num<=0||!*episode_slug||strlen(episode_slug)>200||strpbrk(episode_slug,"\r\n\t"))continue;
            Entry *e=&entries[used++];
            e->id=id;e->episode=num;
            snprintf(e->title,sizeof(e->title),"EPISODE %d",num);
            strcpy(e->kind,"hi-episode");
            strcpy(e->meta,"HIANIME / AUTOMATIC SOURCE");
            strcpy(e->url,episode_slug);
        }
    json_object_put(root);
    return 0;
}

static int hianime_stream(const char *embed,Entry *entry){
    const char *key="otaku-embed-v1";
    Buffer body={NULL,0,2*1024*1024};
    if(fetch_referred(embed,&body,HIANIME_SITE "/")||!body.data){free(body.data);return 0;}
    const char *start=strstr(body.data,"window.__P=\"");
    if(start)start+=sizeof("window.__P=\"")-1;
    const char *end=start?strchr(start,'"'):NULL;
    char encoded[8193];
    unsigned char data[6145];
    int n=-1;
    if(end&&end>start&&(size_t)(end-start)<sizeof(encoded)){
        memcpy(encoded,start,(size_t)(end-start));
        encoded[end-start]=0;
        n=mega_decode(encoded,data,sizeof(data));
    }
    free(body.data);
    if(n<=0)return 0;
    for(int i=0;i<n;i++)data[i]^=(unsigned char)key[i%strlen(key)];
    data[n]=0;
    json_object *root=json_tokener_parse((char*)data);
    const char *url=string(root,"src");
    int valid=!strncmp(url,"https://",8)&&strlen(url)<sizeof(entry->url)&&!strpbrk(url,"\r\n\t");
    if(valid)strcpy(entry->url,url);
    if(root)json_object_put(root);
    return valid;
}

static int hianime_source(const char *slug,int id,int episode,const char *server){
    json_object *root=hianime_object("episode",slug);
    if(!root)return -1;
    json_object *links=field(field(root,"episode"),"link");
    const char *types[]={"sub","dub"};
    for(int i=0;i<2;i++){
        if(*server&&strcasecmp(server,types[i]))continue;
        json_object *rows=field(links,types[i]);
        if(!rows||!json_object_is_type(rows,json_type_array))continue;
        for(size_t j=0;j<(size_t)json_object_array_length(rows);j++){
            json_object *item=json_object_array_get_idx(rows,j);
            if(!item||!json_object_is_type(item,json_type_string))continue;
            const char *embed=json_object_get_string(item);
            if(strncmp(embed,ZOKO_SITE "/stream/",sizeof(ZOKO_SITE "/stream/")-1)||strpbrk(embed,"\r\n\t"))continue;
            Entry *entry=&entries[used];
            if(*server&&!hianime_stream(embed,entry))continue;
            strcpy(entry->title,*server?"AUTO":i==0?"SUB":"DUB");
            strcpy(entry->kind,*server?"source":"server");
            strcpy(entry->meta,"HIANIME");
            entry->id=id;entry->episode=episode;
            used++;
            break;
        }
    }
    json_object_put(root);
    total=used;
    return used?0:-1;
}
