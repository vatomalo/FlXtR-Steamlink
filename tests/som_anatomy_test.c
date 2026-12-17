#include <assert.h>
#include "../src/som_anatomy.h"

int main(void){
    const SomAnatomyOrigin origin={100,200};
    const SomAnatomyPoint body_neck={9,13},head_neck={4,11};
    SomAnatomyOrigin head=som_anatomy_attach(origin,body_neck,head_neck);
    assert(head.x==105&&head.y==202);
    SomAnatomyPoint mirrored=som_anatomy_transform((SomAnatomyPoint){2,7},16,1,1,1);
    assert(mirrored.x==13&&mirrored.y==7);
    SomAnatomyPoint scaled=som_anatomy_transform((SomAnatomyPoint){3,5},16,0,3,2);
    assert(scaled.x==5&&scaled.y==8); /* nearest native-pixel centre */
    assert(som_body_rigs[SOM_BODY_BOY].height!=som_body_rigs[SOM_BODY_SPRITE].height);
    assert(som_body_rigs[SOM_BODY_GIRL].shoulder_width!=som_body_rigs[SOM_BODY_SPRITE].shoulder_width);
    SomRigOverrides frame={0};
    frame.present[SOM_ANIM_WALK][SOM_FACE_LEFT]=1;
    frame.delta[SOM_ANIM_WALK][SOM_FACE_LEFT]=(SomAnatomyPoint){-1,2};
    SomAnatomyPoint socket=som_anatomy_socket(&som_body_rigs[SOM_BODY_BOY],&frame,
                                              SOM_FACE_LEFT,SOM_ANIM_WALK);
    assert(socket.x==7&&socket.y==14);
    socket=som_anatomy_socket(&som_body_rigs[SOM_BODY_BOY],&frame,
                              SOM_FACE_LEFT,SOM_ANIM_IDLE);
    assert(socket.x==8&&socket.y==12);
    uint8_t body[48u*48u]={0};SomAnatomyPoint neck={0,0};unsigned neck_width=0;
    body[18u*48u+23u]=6;body[18u*48u+24u]=7;body[18u*48u+25u]=6;
    body[30u*48u+10u]=6; /* an arm outside the face band cannot move the socket */
    assert(som_anatomy_skin_socket(body,48,48,48,SOM_BODY_SPRITE,24,0,&neck,&neck_width));
    assert(neck.x==24&&neck.y==18&&neck_width==3);
    assert(!som_anatomy_skin_socket(body,48,48,48,SOM_BODY_GIRL,40,0,&neck,NULL));
    return 0;
}
