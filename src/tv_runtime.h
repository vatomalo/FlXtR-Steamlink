#ifndef FLXTR_TV_RUNTIME_H
#define FLXTR_TV_RUNTIME_H
#include <stdlib.h>
#include <time.h>

#define TV_SHORTLIST 4
#define TV_OVERRUN_SECONDS (30*60)
#define TV_RUNTIME_REJECTED 49

/* The limit is exclusive. Thirty minutes of overrun is already too long. */
static inline int tv_runtime_fits(double duration,double budget){
    return budget<=0||duration<=0||duration<budget+TV_OVERRUN_SECONDS;
}
static inline double tv_runtime_budget(double resume){
    const char *value=getenv("FLXTR_TV_RUNTIME_BUDGET");
    double budget=value?atof(value):0;
    const char *deadline=getenv("FLXTR_TV_SLOT_END");
    if(deadline){
        double remaining=atof(deadline)-(double)time(NULL)+resume;
        if(remaining<1)remaining=1;
        if(budget<=0||remaining<budget)budget=remaining;
    }
    return budget;
}
static inline int tv_estimated_seconds(const char *meta){
    const char prefix[]="TV MODE / ";
    for(unsigned i=0;i<sizeof(prefix)-1;i++)if(meta[i]!=prefix[i])return 0;
    const char *runtime=meta+sizeof(prefix)-1;
    if(*runtime=='~')runtime++;
    int minutes=atoi(runtime);
    return minutes>0&&minutes<=240?60*minutes:0;
}
#endif
