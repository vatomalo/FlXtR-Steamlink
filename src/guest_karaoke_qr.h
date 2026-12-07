#ifndef FLXTR_GUEST_KARAOKE_QR_H
#define FLXTR_GUEST_KARAOKE_QR_H
#include <stdlib.h>
#include <string.h>
#include "vendor/qrcodegen.c"

#define GUEST_QR_BUFFER qrcodegen_BUFFER_LEN_FOR_VERSION(8)
#define GUEST_QR_BORDER 4
static inline int guest_qr_encode(uint8_t code[GUEST_QR_BUFFER]){
    const char *url=getenv("FLXTR_GUEST_KARAOKE_URL");
    if(!url||!*url)return 0;
    uint8_t work[GUEST_QR_BUFFER];
    return qrcodegen_encodeText(url,work,code,qrcodegen_Ecc_MEDIUM,1,8,qrcodegen_Mask_AUTO,true)
        ?qrcodegen_getSize(code):0;
}
typedef struct {
    const uint32_t *pixels;
    int width,height;
    int x,y,draw_width,draw_height;
} GuestOverlayPanel;

static inline void guest_overlay_blit(uint32_t *pixels,int stride,const GuestOverlayPanel *panel){
    for(int y=0;y<panel->draw_height;y++){
        uint32_t *row=pixels+(panel->y+y)*stride+panel->x;
        const uint32_t *source=panel->pixels+(y*panel->height/panel->draw_height)*panel->width;
        for(int x=0;x<panel->draw_width;x++)row[x]=source[x*panel->width/panel->draw_width];
    }
}

static inline void guest_overlay_compose(uint32_t *pixels,int stride,int width,int height,
                                         const GuestOverlayPanel *panel,const GuestOverlayPanel *notice,
                                         const uint8_t code[GUEST_QR_BUFFER],int modules,
                                         int qr_x,int qr_y,int qr_width,int qr_height){
    for(int y=0;y<height;y++)memset(pixels+y*stride,0,(size_t)width*sizeof(*pixels));
    if(panel)guest_overlay_blit(pixels,stride,panel);
    if(notice)guest_overlay_blit(pixels,stride,notice);
    if(!modules)return;
    int cells=modules+2*GUEST_QR_BORDER;
    for(int y=0;y<qr_height;y++){
        uint32_t *row=pixels+(qr_y+y)*stride+qr_x;
        for(int x=0;x<qr_width;x++){
            int dark=qrcodegen_getModule(code,x*cells/qr_width-GUEST_QR_BORDER,
                                        y*cells/qr_height-GUEST_QR_BORDER);
            row[x]=dark?0xff000000:0xffffffff;
        }
    }
}
#endif
