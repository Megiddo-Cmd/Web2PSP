#include "graphics.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static void le16(uint8_t*p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void le32(uint8_t*p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
int main(void){uint32_t pixels[16]={0},decoded[2]={0};GraphicsContext g;uint8_t rgba[]={0,0,255,128},bmp[62]={0};int w=0,h=0;
 assert(graphics_init(&g,pixels,3,3,4));graphics_set_fill_color(&g,0xFFFF0000u);graphics_fill_rect(&g,-1,-1,3,3);assert(pixels[0]==0xFFFF0000u&&pixels[2]==0&&pixels[3]==0);
 assert(graphics_save(&g));graphics_set_fill_color(&g,0xFF00FF00u);assert(graphics_restore(&g));graphics_fill_rect(&g,2,2,8,8);assert(pixels[10]==0xFFFF0000u);
 graphics_set_stroke_color(&g,0xFF0000FFu);graphics_set_line_width(&g,1);graphics_draw_line(&g,0,2,2,2);assert(pixels[8]==0xFF0000FFu);
 { GraphicsGradientStop stops[2]={{0.0f,0xFFFF0000u},{1.0f,0xFF0000FFu}};int tri[]={0,0,3,0,0,3};
   graphics_clear(&g,0);graphics_fill_linear_gradient_rect(&g,0,0,3,1,0,0,2,0,stops,2);
   assert(((pixels[1]>>16)&255u)==64u&&(pixels[1]&255u)==191u);
   graphics_set_fill_color(&g,0xFF00FF00u);graphics_fill_polygon(&g,tri,3);assert(pixels[0]==0xFF00FF00u);
 }
 graphics_draw_rgba8888(&g,0,0,rgba,1,1);assert((pixels[0]>>24)==255&&(pixels[0]&255)>0);graphics_clear_rect(&g,0,0,1,1);assert(pixels[0]==0);
 bmp[0]='B';bmp[1]='M';le32(bmp+2,sizeof(bmp));le32(bmp+10,54);le32(bmp+14,40);le32(bmp+18,2);le32(bmp+22,1);le16(bmp+26,1);le16(bmp+28,24);le32(bmp+34,8);bmp[54+2]=255;bmp[54+3]=255;
 assert(graphics_decode_bmp(bmp,sizeof(bmp),decoded,2,&w,&h));assert(w==2&&h==1&&decoded[0]==0xFFFF0000u&&decoded[1]==0xFF0000FFu);graphics_draw_argb8888(&g,1,1,decoded,2,1);assert(pixels[5]==0xFFFF0000u&&pixels[6]==0xFF0000FFu);
 assert(!graphics_decode_bmp(bmp,40,decoded,2,&w,&h));assert(!graphics_init(&g,pixels,4097,1,4097));puts("graphics adapter tests passed");return 0;}
