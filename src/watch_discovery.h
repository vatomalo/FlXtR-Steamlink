#ifndef FLXTR_WATCH_DISCOVERY_H
#define FLXTR_WATCH_DISCOVERY_H
#include <ctype.h>
#include <stdio.h>
#include <string.h>

enum { WATCH_GENRES=7, WATCH_SUBGENRES=3, WATCH_TOPICS=WATCH_GENRES*WATCH_SUBGENRES };
typedef struct { const char *label, *query, *terms; } WatchTopic;
static const char *const watch_genres[WATCH_GENRES]={
    "HORROR","SCI-FI","FANTASY","ACTION","CRIME","COMEDY","ROMANCE"
};
static const WatchTopic watch_topics[WATCH_TOPICS]={
    {"ZOMBIE APOCALYPSE","zombie apocalypse","zombie|undead|walking dead|infected"},
    {"SUPERNATURAL HORROR","supernatural horror","haunting|possess|demonic|paranormal|ghost"},
    {"SURVIVAL HORROR","survival horror","survival|stranded|creature|trapped"},
    {"CYBERPUNK","cyberpunk","cyberpunk|cyborg|megacorporation|dystopian future"},
    {"SPACE OPERA","space opera","spaceship|galactic|interstellar|space opera"},
    {"TIME TRAVEL","time travel","time travel|time loop|travels through time|time machine"},
    {"DARK FANTASY","dark fantasy","dark fantasy|sorcery|demon|witchcraft|curse"},
    {"EPIC FANTASY","epic fantasy","magic|dragon|sorcery|mythical"},
    {"ISEKAI","isekai","isekai|another world|reincarnated|transported to a"},
    {"MARTIAL ARTS","martial arts","martial arts|kung fu|karate|samurai|ninja"},
    {"ESPIONAGE","espionage action","spy|espionage|secret agent|intelligence agent"},
    {"POST-APOCALYPTIC","post apocalyptic action","apocalypse|post-apocalyptic|wasteland|fallen civilization"},
    {"DETECTIVE","detective mystery","detective|investigator|police|solves crimes"},
    {"HEIST","heist crime","heist|robbery|bank robbers|master thief"},
    {"ORGANIZED CRIME","organized crime","gangster|mafia|cartel|organized crime|crime family"},
    {"DARK COMEDY","dark comedy","dark comedy|black comedy|satire|darkly comic"},
    {"WORKPLACE COMEDY","workplace comedy","workplace|office|co-workers|coworkers|employees"},
    {"PARODY","parody comedy","parody|spoof|satire"},
    {"ROMANTIC COMEDY","romantic comedy","romantic comedy|rom-com|romcom"},
    {"PERIOD ROMANCE","period romance","period romance|regency|victorian|historical romance"},
    {"COMING OF AGE","coming of age romance","first love|coming of age|coming-of-age|high school"}
};
static inline const char *watch_topic_label(int topic){
    return topic>0&&topic<=WATCH_TOPICS?watch_topics[topic-1].label:"ANY";
}
static inline void watch_trailer_query(char *out,size_t capacity,int tab,int genre,int subgenre){
    static const char *const kind[]={"movies","series","anime"};
    const char *topic=subgenre?watch_topics[genre*WATCH_SUBGENRES+subgenre-1].query:watch_genres[genre];
    snprintf(out,capacity,"%s %s official trailer",topic,kind[tab]);
}
static inline int watch_has_term(const char *text,const char *term,size_t length){
    for(;*text;text++){
        size_t i=0;
        while(i<length&&text[i]&&tolower((unsigned char)text[i])==term[i])i++;
        if(i==length)return 1;
    }
    return 0;
}
static inline int watch_topic_matches(int topic,const char *title,const char *overview){
    if(topic<=0||topic>WATCH_TOPICS)return 1;
    const char *term=watch_topics[topic-1].terms;
    while(*term){
        size_t length=strcspn(term,"|");
        if(watch_has_term(title,term,length)||watch_has_term(overview,term,length))return 1;
        term+=length;if(*term)term++;
    }
    return 0;
}
#endif
