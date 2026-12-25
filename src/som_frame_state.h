/* What som_frame.h keeps (declared early: most of the file reads it). */
typedef struct {
    uint8_t active,facing,pal,family,colours[32];
    uint16_t x,y,pose,weapon;
} SomFrameActor;
typedef struct {
    int8_t made;                    /* 0 not asked yet, 1 there, -1 not on the screen */
    uint8_t known;                  /* a checked pose (som_rig_see) */
    int x0,y0;
    uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];
} SomFrameHero;
static struct {
    unsigned long id;
    unsigned map,light;             /* light 0..15: what is on the screen, not what comes next */
    uint8_t valid,captured,field;   /* field: no fade, no map change */
    uint8_t was_shown;              /* the last frame was composed, and not black since */
    SomFrameActor actor[3];
    SomFrameHero hero[3];
    const uint8_t *vram;
    unsigned long torn;             /* the game's shadow was not what was drawn */
} frame;
