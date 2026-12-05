#include "render.h"
#include "font_data.h"
#include "canvas2d.h"
#include <pspgu.h>
#include <pspdisplay.h>
#define SCREEN_W CANVAS2D_WIDTH
#define SCREEN_H CANVAS2D_HEIGHT
#define TEX_W 512
#define TEX_H 512
#define MAX_LIST (256*1024)
static unsigned int __attribute__((aligned(16))) display_list[MAX_LIST/4];
static unsigned int __attribute__((aligned(16))) canvas_gu_pixels[TEX_W*TEX_H];
static const uint32_t *canvas_pixels;
typedef struct __attribute__((packed)) { unsigned short u,v; unsigned int color; short x,y,z; } TextureVertex;
typedef struct __attribute__((packed)) { unsigned int color; short x,y,z; } ColorVertex;
static const FontGlyph *lookup(uint32_t cp,int bold){const FontGlyph*fallback=NULL;for(unsigned i=0;i<FONT_GLYPH_COUNT;i++){if(font_glyphs[i].cp==cp&&font_glyphs[i].bold==(unsigned)bold)return &font_glyphs[i];if(font_glyphs[i].cp==cp)fallback=&font_glyphs[i];}if(fallback)return fallback;for(unsigned i=0;i<FONT_GLYPH_COUNT;i++)if(font_glyphs[i].cp=='?'&&font_glyphs[i].bold==(unsigned)bold)return &font_glyphs[i];return NULL;}
void renderer_set_canvas_pixels(const uint32_t *pixels){canvas_pixels=pixels;}
void renderer_init(void){sceGuInit();sceGuStart(GU_DIRECT,display_list);sceGuDrawBuffer(GU_PSM_8888,(void*)0,512);sceGuDispBuffer(SCREEN_W,SCREEN_H,(void*)0x88000,512);sceGuOffset(2048-(SCREEN_W/2),2048-(SCREEN_H/2));sceGuViewport(2048,2048,SCREEN_W,SCREEN_H);sceGuDepthRange(65535,0);sceGuScissor(0,0,SCREEN_W,SCREEN_H);sceGuEnable(GU_SCISSOR_TEST);sceGuEnable(GU_TEXTURE_2D);sceGuTexMode(GU_PSM_8888,0,0,0);sceGuTexImage(0,FONT_TEX_W,FONT_TEX_H,FONT_TEX_W,font_pixels);sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGBA);sceGuTexFilter(GU_NEAREST,GU_NEAREST);sceGuTexWrap(GU_CLAMP,GU_CLAMP);sceGuEnable(GU_BLEND);sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuDisplay(GU_TRUE);}
static unsigned int gu_color(uint32_t c){unsigned a=(c>>24)&255,r=(c>>16)&255,g=(c>>8)&255,b=c&255;return GU_RGBA(r,g,b,a);}
static int adv(uint32_t cp,int size){if(cp==' ')return size/3+1;if(cp<128)return(size*3+4)/8;if(cp>=0x1100)return size;return size*2/3;}
static void draw_canvas_layer(void) {
    if (!canvas_pixels) return;
    TextureVertex v[2] = {
        {0, 0, GU_RGBA(255,255,255,255), 0, 0, 0},
        {SCREEN_W, SCREEN_H, GU_RGBA(255,255,255,255), SCREEN_W, SCREEN_H, 0}
    };
    for (int y = 0; y < SCREEN_H; y++) {
        for (int x = 0; x < SCREEN_W; x++) {
            uint32_t p = canvas_pixels[y*TEX_W+x];
            canvas_gu_pixels[y*TEX_W+x] = (p&0xff000000u) | ((p&0x000000ffu)<<16) |
                                          (p&0x0000ff00u) | ((p&0x00ff0000u)>>16);
        }
    }
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888,0,0,0);
    sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST,GU_NEAREST);
    sceGuTexImage(0,TEX_W,TEX_H,TEX_W,canvas_gu_pixels);
    sceGuDrawArray(GU_SPRITES,GU_TEXTURE_16BIT|GU_COLOR_8888|GU_VERTEX_16BIT|GU_TRANSFORM_2D,2,0,v);
}
void renderer_frame(const TextLayout*l,int scroll) {
    sceGuStart(GU_DIRECT,display_list);
    sceGuClearColor(GU_RGBA(248,248,244,255));
    sceGuClear(GU_COLOR_BUFFER_BIT);
    draw_canvas_layer();
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888,0,0,0);
    sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST,GU_NEAREST);
    sceGuTexImage(0,FONT_TEX_W,FONT_TEX_H,FONT_TEX_W,font_pixels);
    for(size_t i=0;i<l->count;i++) {
        const LayoutGlyph*g=&l->glyphs[i];
        int y=g->y-scroll;
        if(y+g->size<0||y>=SCREEN_H)continue;
        const FontGlyph*f=lookup(g->codepoint,g->bold);
        if(!f)continue;
        int w=adv(g->codepoint,g->size),h=g->size+2;
        unsigned int color=f->color_emoji?GU_RGBA(255,255,255,255):gu_color(g->color);
        TextureVertex v[2]={{f->x,f->y,color,g->x,y,0},
                            {(unsigned short)(f->x+f->w),(unsigned short)(f->y+f->h),color,g->x+w,y+h,0}};
        sceGuDrawArray(GU_SPRITES,GU_TEXTURE_16BIT|GU_COLOR_8888|GU_VERTEX_16BIT|GU_TRANSFORM_2D,2,0,v);
        if(g->underline) {
            ColorVertex line[2]={{color,g->x,(short)(y+h-1),0},{color,(short)(g->x+w),(short)(y+h-1),0}};
            sceGuDisable(GU_TEXTURE_2D);
            sceGuDrawArray(GU_LINES,GU_COLOR_8888|GU_VERTEX_16BIT|GU_TRANSFORM_2D,2,0,line);
            sceGuEnable(GU_TEXTURE_2D);
        }
    }
    sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuSwapBuffers();
}
