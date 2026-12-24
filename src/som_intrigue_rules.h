#ifndef FLXTR_SOM_INTRIGUE_RULES_H
#define FLXTR_SOM_INTRIGUE_RULES_H
/* The four rulesets on one engine (som_intrigue.h). */
#include "som_intrigue_court.h"
#include "som_intrigue_guild.h"
#include "som_intrigue_mystery.h"
#include "som_intrigue_hunt.h"
static const ItRules *it_rules(unsigned mode){
    static const ItRules *const r[IT_MODES]={&ct_rules,&gd_rules,&my_rules,&th_rules};
    return r[mode%IT_MODES];
}
static inline unsigned it_ending(const ItGame *s){
    switch(s->mode){case IT_COURT:return s->u.ct.ending;case IT_GUILD:return s->u.gd.ending;case IT_MYSTERY:return s->u.my.ending;default:return s->u.th.ending;}
}
static inline const char *it_ending_name(unsigned mode,unsigned e){
    switch(mode){case IT_COURT:return ct_ending_name[e%CT_ENDINGS];case IT_GUILD:return gd_ending_name[e%GD_ENDINGS];case IT_MYSTERY:return my_ending_name[e%MY_ENDINGS];default:return th_ending_name[e%TH_ENDINGS];}
}
#endif
