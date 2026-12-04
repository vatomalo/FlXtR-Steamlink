#ifndef FLXTR_PROVIDER_ORDER_H
#define FLXTR_PROVIDER_ORDER_H
/* Preferences may reorder Flixer mirrors, never the provider fallback order. */
static inline int provider_rank(const char *server){
    return !strcmp(server,"fmovies")?1:!strcmp(server,"sflix")?2:0;
}
static inline const char *source_provider(const char *meta){
    if(!strncmp(meta,"alpha / ",8)||!strncmp(meta,"bravo / ",8)||
       !strncmp(meta,"charlie / ",10)||!strncmp(meta,"delta / ",8)||
       !strncmp(meta,"echo / ",7))return "flixer";
    if(!strcmp(meta,"HIANIME"))return "hianime";
    return !strncmp(meta,"SFLIX / ",8)?"sflix":!strncmp(meta,"FMOVIES / ",10)?"fmovies":"";
}
#endif
