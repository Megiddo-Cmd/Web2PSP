#include "graphics.h"
#include <limits.h>
#include <math.h>
#include <string.h>
#define GRAPHICS_MAX_DIMENSION 4096
#define GRAPHICS_MAX_STRIDE 16384
#define GRAPHICS_MAX_LINE_WIDTH 256

static int valid(const GraphicsContext *ctx){return ctx&&ctx->surface.pixels&&ctx->surface.width>0&&ctx->surface.height>0&&ctx->surface.stride>=ctx->surface.width;}
static uint32_t blend_argb(uint32_t dst,uint32_t src){unsigned sa=src>>24,da=dst>>24,inv=255u-sa,oa=sa+(da*inv+127u)/255u;unsigned sr=(src>>16)&255u,sg=(src>>8)&255u,sb=src&255u,dr=(dst>>16)&255u,dg=(dst>>8)&255u,db=dst&255u,r,g,b;if(!oa)return 0;r=(sr*sa*255u+dr*da*inv+oa*127u)/(oa*255u);g=(sg*sa*255u+dg*da*inv+oa*127u)/(oa*255u);b=(sb*sa*255u+db*da*inv+oa*127u)/(oa*255u);return(oa<<24)|(r<<16)|(g<<8)|b;}
int graphics_init(GraphicsContext*ctx,uint32_t*pixels,int width,int height,int stride){if(!ctx||!pixels||width<=0||height<=0||width>GRAPHICS_MAX_DIMENSION||height>GRAPHICS_MAX_DIMENSION||stride<width||stride>GRAPHICS_MAX_STRIDE||(size_t)stride>SIZE_MAX/(size_t)height/sizeof(uint32_t))return 0;memset(ctx,0,sizeof(*ctx));ctx->surface.pixels=pixels;ctx->surface.width=width;ctx->surface.height=height;ctx->surface.stride=stride;ctx->state.fill_color=0xff000000u;ctx->state.stroke_color=0xff000000u;ctx->state.line_width=1;return 1;}
void graphics_set_fill_color(GraphicsContext*ctx,uint32_t c){if(valid(ctx))ctx->state.fill_color=c;}
void graphics_set_stroke_color(GraphicsContext*ctx,uint32_t c){if(valid(ctx))ctx->state.stroke_color=c;}
void graphics_set_line_width(GraphicsContext*ctx,unsigned w){if(valid(ctx)){if(w<1)w=1;if(w>GRAPHICS_MAX_LINE_WIDTH)w=GRAPHICS_MAX_LINE_WIDTH;ctx->state.line_width=w;}}
int graphics_save(GraphicsContext*ctx){if(!valid(ctx)||ctx->save_depth>=sizeof(ctx->saved)/sizeof(ctx->saved[0]))return 0;ctx->saved[ctx->save_depth++]=ctx->state;return 1;}
int graphics_restore(GraphicsContext*ctx){if(!valid(ctx)||!ctx->save_depth)return 0;ctx->state=ctx->saved[--ctx->save_depth];return 1;}
static void fill_clipped(GraphicsContext*ctx,int x,int y,int w,int h,uint32_t c){int64_t x0=x,y0=y,x1,y1;int row;if(!valid(ctx)||w<=0||h<=0)return;x1=x0+(int64_t)w;y1=y0+(int64_t)h;if(x0<0)x0=0;if(y0<0)y0=0;if(x1>ctx->surface.width)x1=ctx->surface.width;if(y1>ctx->surface.height)y1=ctx->surface.height;if(x0>=x1||y0>=y1)return;for(row=(int)y0;row<(int)y1;row++){uint32_t*dst=ctx->surface.pixels+(size_t)row*ctx->surface.stride+(size_t)x0;int col;for(col=(int)x0;col<(int)x1;col++){*dst=blend_argb(*dst,c);dst++;}}}
static void clear_clipped(GraphicsContext*ctx,int x,int y,int w,int h){int64_t x0=x,y0=y,x1,y1;int row;if(!valid(ctx)||w<=0||h<=0)return;x1=x0+(int64_t)w;y1=y0+(int64_t)h;if(x0<0)x0=0;if(y0<0)y0=0;if(x1>ctx->surface.width)x1=ctx->surface.width;if(y1>ctx->surface.height)y1=ctx->surface.height;if(x0>=x1||y0>=y1)return;for(row=(int)y0;row<(int)y1;row++){uint32_t*d=ctx->surface.pixels+(size_t)row*ctx->surface.stride+(size_t)x0;int col;for(col=(int)x0;col<(int)x1;col++)*d++=0;}}
void graphics_clear(GraphicsContext*ctx,uint32_t c){int y;if(!valid(ctx))return;for(y=0;y<ctx->surface.height;y++){uint32_t*r=ctx->surface.pixels+(size_t)y*ctx->surface.stride;int x;for(x=0;x<ctx->surface.width;x++)r[x]=c;}}
void graphics_clear_rect(GraphicsContext*ctx,int x,int y,int w,int h){clear_clipped(ctx,x,y,w,h);}
void graphics_fill_rect(GraphicsContext*ctx,int x,int y,int w,int h){if(valid(ctx))fill_clipped(ctx,x,y,w,h,ctx->state.fill_color);}
uint32_t graphics_blend_pixel(uint32_t destination,uint32_t source){return blend_argb(destination,source);}
static unsigned lerp_channel(unsigned a,unsigned b,float t){float v=(float)a+((float)b-(float)a)*t;if(v<0)v=0;if(v>255)v=255;return(unsigned)(v+0.5f);}
static uint32_t lerp_color(uint32_t a,uint32_t b,float t){return(lerp_channel(a>>24,b>>24,t)<<24)|(lerp_channel((a>>16)&255,(b>>16)&255,t)<<16)|(lerp_channel((a>>8)&255,(b>>8)&255,t)<<8)|lerp_channel(a&255,b&255,t);}
static uint32_t sample_gradient(const GraphicsGradientStop *stops, size_t count, float t) {
 if (t <= stops[0].offset) return stops[0].color;
 if (t >= stops[count-1].offset) return stops[count-1].color;
 for (size_t i = 1; i < count; ++i) {
  if (t <= stops[i].offset) {
   float span = stops[i].offset - stops[i-1].offset;
   float u = span > 1e-6f ? (t - stops[i-1].offset) / span : 1.0f;
   return lerp_color(stops[i-1].color, stops[i].color, u);
  }
 }
 return stops[count-1].color;
}
void graphics_fill_linear_gradient_rect(GraphicsContext *ctx, int x, int y, int w, int h,
                                        float x0, float y0, float x1, float y1,
                                        const GraphicsGradientStop *stops, size_t count) {
 int64_t left=x, top=y, right, bottom;
 float dx=x1-x0, dy=y1-y0, len2=dx*dx+dy*dy;
 if (!valid(ctx) || !stops || !count || count>16 || w<=0 || h<=0) return;
 right=left+(int64_t)w; bottom=top+(int64_t)h;
 if (left<0) left=0;
 if (top<0) top=0;
 if (right>ctx->surface.width) right=ctx->surface.width;
 if (bottom>ctx->surface.height) bottom=ctx->surface.height;
 if (left>=right || top>=bottom) return;
 if (fabsf(dx)<1e-6f) {
  for (int py=(int)top; py<(int)bottom; ++py) {
   float t=len2>1e-6f?((py+0.5f-y0)*dy/len2):1.0f;
   uint32_t c=sample_gradient(stops,count,t);
   uint32_t *dst=ctx->surface.pixels+(size_t)py*ctx->surface.stride+(size_t)left;
   for (int px=(int)left; px<(int)right; ++px) { *dst=blend_argb(*dst,c); ++dst; }
  }
 } else if (fabsf(dy)<1e-6f) {
  for (int px=(int)left; px<(int)right; ++px) {
   float t=len2>1e-6f?((px+0.5f-x0)*dx/len2):1.0f;
   uint32_t c=sample_gradient(stops,count,t);
   for (int py=(int)top; py<(int)bottom; ++py) {
    uint32_t *dst=ctx->surface.pixels+(size_t)py*ctx->surface.stride+(size_t)px;
    *dst=blend_argb(*dst,c);
   }
  }
 } else {
  for (int py=(int)top; py<(int)bottom; ++py) {
   for (int px=(int)left; px<(int)right; ++px) {
    float t=(((px+0.5f-x0)*dx+(py+0.5f-y0)*dy)/len2);
    uint32_t *dst=ctx->surface.pixels+(size_t)py*ctx->surface.stride+(size_t)px;
    *dst=blend_argb(*dst,sample_gradient(stops,count,t));
   }
  }
 }
}
void graphics_fill_polygon(GraphicsContext*ctx,const int*xy,size_t count){
 double intersections[512];int miny=INT_MAX,maxy=INT_MIN;
 if(!valid(ctx)||!xy||count<3||count>512)return;
 for(size_t i=0;i<count;i++){int y=xy[i*2+1];if(y<miny)miny=y;if(y>maxy)maxy=y;}
 if (miny < 0) miny = 0;
 if (maxy > ctx->surface.height) maxy = ctx->surface.height;
 for(int py=miny;py<maxy;py++){
  double sy=(double)py+0.5;size_t n=0;
  for(size_t i=0,j=count-1;i<count;j=i++){
   double xi=xy[i*2],yi=xy[i*2+1],xj=xy[j*2],yj=xy[j*2+1];
   if((yi<=sy&&yj>sy)||(yj<=sy&&yi>sy)){if(n<512)intersections[n++]=xi+(sy-yi)*(xj-xi)/(yj-yi);}
  }
  for(size_t i=1;i<n;i++){double v=intersections[i];size_t j=i;while(j&&intersections[j-1]>v){intersections[j]=intersections[j-1];j--;}intersections[j]=v;}
  for(size_t i=0;i+1<n;i+=2){int left=(int)ceil(intersections[i]-0.5),right=(int)ceil(intersections[i+1]-0.5);if(right>left)fill_clipped(ctx,left,py,right-left,1,ctx->state.fill_color);}
 }
}
void graphics_stroke_rect(GraphicsContext*ctx,int x,int y,int w,int h){int64_t right,bottom;unsigned t;if(!valid(ctx)||w<=0||h<=0)return;right=(int64_t)x+w;bottom=(int64_t)y+h;t=ctx->state.line_width;if((int64_t)t>h)t=(unsigned)h;fill_clipped(ctx,x,y,w,(int)t,ctx->state.stroke_color);if(h>(int)t)fill_clipped(ctx,x,(int)(bottom-t),w,(int)t,ctx->state.stroke_color);if(w>(int)t){fill_clipped(ctx,x,y,(int)t,h,ctx->state.stroke_color);if(right-x>(int64_t)t)fill_clipped(ctx,(int)(right-t),y,(int)t,h,ctx->state.stroke_color);}}
static void plot_brush(GraphicsContext*ctx,int x,int y){unsigned w=ctx->state.line_width;int off=(int)(w-1)/2;fill_clipped(ctx,x-off,y-off,(int)w,(int)w,ctx->state.stroke_color);}
void graphics_draw_line(GraphicsContext*ctx,int x1,int y1,int x2,int y2){int64_t dx64,dy64;int dx,dy,sx,sy,err;if(!valid(ctx)||x1< -GRAPHICS_MAX_DIMENSION||x1>GRAPHICS_MAX_DIMENSION*2||x2< -GRAPHICS_MAX_DIMENSION||x2>GRAPHICS_MAX_DIMENSION*2||y1< -GRAPHICS_MAX_DIMENSION||y1>GRAPHICS_MAX_DIMENSION*2||y2< -GRAPHICS_MAX_DIMENSION||y2>GRAPHICS_MAX_DIMENSION*2)return;dx64=(int64_t)x2-x1;dy64=(int64_t)y2-y1;dx=(int)(dx64<0?-dx64:dx64);dy=(int)(dy64<0?-dy64:dy64);sx=x1<x2?1:-1;sy=y1<y2?1:-1;err=dx-dy;for(;;){int e2;plot_brush(ctx,x1,y1);if(x1==x2&&y1==y2)break;e2=err*2;if(e2> -dy){err-=dy;x1+=sx;}if(e2<dx){err+=dx;y1+=sy;}}}
static uint32_t blend_rgba(uint32_t dst,const uint8_t*s){uint32_t src=((uint32_t)s[3]<<24)|((uint32_t)s[0]<<16)|((uint32_t)s[1]<<8)|s[2];return blend_argb(dst,src);}
static int clip_source(const GraphicsContext*ctx,int x,int y,int w,int h,int64_t*sx0,int64_t*sy0,int64_t*sx1,int64_t*sy1){if(!valid(ctx)||w<=0||h<=0||w>GRAPHICS_MAX_DIMENSION||h>GRAPHICS_MAX_DIMENSION)return 0;*sx0=x<0?-(int64_t)x:0;*sy0=y<0?-(int64_t)y:0;*sx1=w;*sy1=h;if((int64_t)x+*sx1>ctx->surface.width)*sx1=(int64_t)ctx->surface.width-x;if((int64_t)y+*sy1>ctx->surface.height)*sy1=(int64_t)ctx->surface.height-y;return *sx0<*sx1&&*sy0<*sy1;}
void graphics_draw_rgba8888(GraphicsContext*ctx,int x,int y,const uint8_t*rgba,int w,int h){int64_t sx0,sy0,sx1,sy1;int sy;if(!rgba||(size_t)w>SIZE_MAX/4/(size_t)(h>0?h:1)||!clip_source(ctx,x,y,w,h,&sx0,&sy0,&sx1,&sy1))return;for(sy=(int)sy0;sy<(int)sy1;sy++){int sx;for(sx=(int)sx0;sx<(int)sx1;sx++){const uint8_t*s=rgba+((size_t)sy*w+sx)*4;uint32_t*d=ctx->surface.pixels+(size_t)(y+sy)*ctx->surface.stride+(size_t)(x+sx);*d=blend_rgba(*d,s);}}}
void graphics_draw_argb8888(GraphicsContext*ctx,int x,int y,const uint32_t*argb,int w,int h){int64_t sx0,sy0,sx1,sy1;int sy;if(!argb||(size_t)w>SIZE_MAX/sizeof(uint32_t)/(size_t)(h>0?h:1)||!clip_source(ctx,x,y,w,h,&sx0,&sy0,&sx1,&sy1))return;for(sy=(int)sy0;sy<(int)sy1;sy++){int sx;for(sx=(int)sx0;sx<(int)sx1;sx++){uint32_t s=argb[(size_t)sy*w+sx],*d=ctx->surface.pixels+(size_t)(y+sy)*ctx->surface.stride+(size_t)(x+sx);*d=blend_argb(*d,s);}}}
static unsigned mix_channel(unsigned a,unsigned b,unsigned c,unsigned d,double fx,double fy){double top=a+(b-(double)a)*fx,bottom=c+(d-(double)c)*fx,v=top+(bottom-top)*fy;if(v<0)v=0;if(v>255)v=255;return(unsigned)(v+0.5);}
static uint32_t bilinear_argb(const uint32_t*p,int w,int h,double x,double y){int x0=(int)floor(x),y0=(int)floor(y),x1=x0+1,y1=y0+1;double fx=x-x0,fy=y-y0;uint32_t a,b,c,d;unsigned ch[4];if(x0<0)x0=0;if(y0<0)y0=0;if(x1>=w)x1=w-1;if(y1>=h)y1=h-1;if(x0>=w)x0=w-1;if(y0>=h)y0=h-1;a=p[(size_t)y0*w+x0];b=p[(size_t)y0*w+x1];c=p[(size_t)y1*w+x0];d=p[(size_t)y1*w+x1];for(int i=0;i<4;i++){unsigned shift=(unsigned)(24-8*i);ch[i]=mix_channel((a>>shift)&255,(b>>shift)&255,(c>>shift)&255,(d>>shift)&255,fx,fy);}return(ch[0]<<24)|(ch[1]<<16)|(ch[2]<<8)|ch[3];}
void graphics_draw_argb8888_scaled(GraphicsContext*ctx,int dx,int dy,int dw,int dh,const uint32_t*argb,int iw,int ih,int sx,int sy,int sw,int sh){int64_t x0=dx,y0=dy,x1,y1;if(!valid(ctx)||!argb||iw<=0||ih<=0||iw>GRAPHICS_MAX_DIMENSION||ih>GRAPHICS_MAX_DIMENSION||dw<=0||dh<=0||sw<=0||sh<=0||sx<0||sy<0||(int64_t)sx+sw>iw||(int64_t)sy+sh>ih||(size_t)iw>SIZE_MAX/sizeof(uint32_t)/(size_t)ih)return;x1=x0+(int64_t)dw;y1=y0+(int64_t)dh;if(x0<0)x0=0;if(y0<0)y0=0;if(x1>ctx->surface.width)x1=ctx->surface.width;if(y1>ctx->surface.height)y1=ctx->surface.height;if(x0>=x1||y0>=y1)return;for(int y=(int)y0;y<(int)y1;y++){double v=((double)(y-dy)+0.5)*sh/dh-0.5+sy;for(int x=(int)x0;x<(int)x1;x++){double u=((double)(x-dx)+0.5)*sw/dw-0.5+sx;uint32_t sample=bilinear_argb(argb,iw,ih,u,v);uint32_t*dst=ctx->surface.pixels+(size_t)y*ctx->surface.stride+x;*dst=blend_argb(*dst,sample);}}}
static uint16_t bmp_u16(const uint8_t*p){return(uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));}
static uint32_t bmp_u32(const uint8_t*p){return(uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
int graphics_decode_bmp(const uint8_t*b,size_t n,uint32_t*out,size_t cap,int*ow,int*oh){uint32_t offset,dib,compression;int32_t w,sh;unsigned bits,bpp;size_t row,pixels;int y;if(!b||!out||!ow||!oh||n<54||b[0]!='B'||b[1]!='M')return 0;offset=bmp_u32(b+10);dib=bmp_u32(b+14);if(dib<40||(size_t)dib>n-14||(size_t)offset<14+(size_t)dib||(size_t)offset>n)return 0;w=(int32_t)bmp_u32(b+18);sh=(int32_t)bmp_u32(b+22);bits=bmp_u16(b+28);compression=bmp_u32(b+30);if(w<=0||sh==0||sh==INT32_MIN||w>GRAPHICS_MAX_DIMENSION||(sh<0?-sh:sh)>GRAPHICS_MAX_DIMENSION||bmp_u16(b+26)!=1||(bits!=24&&bits!=32)||compression!=0)return 0;*ow=w;*oh=sh<0?-sh:sh;bpp=bits/8;if((size_t)w>SIZE_MAX/bpp)return 0;row=((size_t)w*bpp+3u)&~(size_t)3u;if(row>n-offset||(size_t)*oh>(n-offset)/row||(size_t)w>SIZE_MAX/(size_t)*oh)return 0;pixels=(size_t)w*(size_t)*oh;if(cap<pixels)return 0;for(y=0;y<*oh;y++){int sy=sh>0?*oh-1-y:y,x;const uint8_t*src=b+offset+(size_t)sy*row;for(x=0;x<w;x++){const uint8_t*p=src+(size_t)x*bpp;uint8_t a=bpp==4?p[3]:255;if(bpp==4&&!a)a=255;out[(size_t)y*w+x]=((uint32_t)a<<24)|((uint32_t)p[2]<<16)|((uint32_t)p[1]<<8)|p[0];}}return 1;}
