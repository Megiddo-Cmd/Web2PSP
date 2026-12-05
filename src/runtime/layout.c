#include "layout.h"
#include <string.h>

#define EMOJI_PUA_BASE 0xF0000u
#define EMOJI_PUA_COUNT 0xFFFEu

static uint32_t next_cp(const unsigned char **p){
    const unsigned char*s=*p;uint32_t c;
    if(!*s)return 0;
    if(s[0]<0x80){*p=s+1;return s[0];}
    if((s[0]&0xE0)==0xC0&&s[1]){c=((s[0]&31)<<6)|(s[1]&63);*p=s+2;return c>=0x80?c:0xFFFD;}
    if((s[0]&0xF0)==0xE0&&s[1]&&s[2]){c=((s[0]&15)<<12)|((s[1]&63)<<6)|(s[2]&63);*p=s+3;return c>=0x800&&!(c>=0xD800&&c<=0xDFFF)?c:0xFFFD;}
    if((s[0]&0xF8)==0xF0&&s[1]&&s[2]&&s[3]){c=((s[0]&7)<<18)|((s[1]&63)<<12)|((s[2]&63)<<6)|(s[3]&63);*p=s+4;return c>=0x10000&&c<=0x10FFFF?c:0xFFFD;}
    *p=s+1;return 0xFFFD;
}
static int emoji_base(uint32_t c){return(c>=0x1F000&&c<=0x1FAFF)||(c>=0x2300&&c<=0x23FF)||(c>=0x2600&&c<=0x27BF)||(c>=0x2B00&&c<=0x2BFF)||(c>=0x1F1E6&&c<=0x1F1FF)||c==0x00A9||c==0x00AE||c==0x203C||c==0x2049||c==0x2122||c==0x2139||c==0x3030||c==0x303D||c==0x3297||c==0x3299;}
static int emoji_extend(uint32_t c){return c==0xFE0E||c==0xFE0F||c==0x20E3||(c>=0x1F3FB&&c<=0x1F3FF)||(c>=0xE0020&&c<=0xE007F);}
static uint32_t emoji_hash(const unsigned char*s,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;i++){h^=s[i];h*=16777619u;}return EMOJI_PUA_BASE+(h%EMOJI_PUA_COUNT);}
static uint32_t emoji_cluster(const unsigned char*start,const unsigned char**cursor,uint32_t first){
    const unsigned char*p=*cursor;uint32_t c;
    if(first>=0x1F1E6&&first<=0x1F1FF){const unsigned char*save=p;c=next_cp(&p);if(c>=0x1F1E6&&c<=0x1F1FF)*cursor=p;else p=save;}
    for(;;){const unsigned char*save=p;c=next_cp(&p);if(emoji_extend(c))*cursor=p;else{p=save;break;}}
    p=*cursor;
    for(;;){const unsigned char*save=p;uint32_t join=next_cp(&p);if(join!=0x200D){p=save;break;}const unsigned char*after_join=p;c=next_cp(&p);if(!emoji_base(c)){p=save;break;}*cursor=p;for(;;){save=p;c=next_cp(&p);if(emoji_extend(c))*cursor=p;else{p=save;break;}}p=*cursor;(void)after_join;}
    return emoji_hash(start,(size_t)(*cursor-start));
}
static int width_of(uint32_t c,int size){if(c=='\t')return size*2;if(c==' ')return size/3+1;if(c<128)return(size*3+4)/8;if(c>=0x1100)return size;return size*2/3;}
static void align_line(TextLayout*out,size_t begin,size_t end,int width){
    if(begin>=end)return;
    int left=out->glyphs[begin].x,right=left;TextAlign align=(TextAlign)out->glyphs[begin].align;
    for(size_t i=begin;i<end;i++){LayoutGlyph*g=&out->glyphs[i];if(g->x<left)left=g->x;int r=g->x+width_of(g->codepoint,g->size);if(r>right)right=r;}
    int avail=width-20,used=right-left,shift=0;if(align==ALIGN_CENTER)shift=(avail-used)/2;else if(align==ALIGN_RIGHT)shift=avail-used;if(shift<0)shift=0;
    for(size_t i=begin;i<end;i++)out->glyphs[i].x=(int32_t)(out->glyphs[i].x+shift);
}
void layout_document(const HtmlDocument*d,TextLayout*out,int width){
    memset(out,0,sizeof(*out));if(width<80)width=480;
    int x=10,y=8,line_h=22,base_x=x,content=width-10;size_t line_begin=0;int pending_space=0;
    for(size_t ri=0;ri<d->count;ri++){
        const HtmlRun*r=&d->runs[ri];
        if(r->line_break){align_line(out,line_begin,out->count,width);line_begin=out->count;if(x!=base_x||r->block){y+=line_h+(r->block?6:0);x=base_x;line_h=22;}pending_space=0;continue;}
        int size=r->style.font_size;if(size<8||size>36)size=18;int inset=r->style.margin+r->style.padding;if(inset>40)inset=40;int run_inset=inset;if(x==base_x){x+=run_inset;y+=run_inset;}
        const unsigned char*p=(const unsigned char*)r->text;
        while(*p&&out->count<LAYOUT_MAX_GLYPHS){
            const unsigned char*start=p;uint32_t c=next_cp(&p);if(!c)break;
            if(emoji_base(c))c=emoji_cluster(start,&p,c);
            else if(c==0x200D||c==0xFE0E||c==0xFE0F||c==0x20E3||(c>=0x1F3FB&&c<=0x1F3FF)||(c>=0xE0020&&c<=0xE007F))continue;
            if(c=='\r')continue;
            if(c=='\n'){align_line(out,line_begin,out->count,width);line_begin=out->count;y+=line_h;x=base_x+run_inset;line_h=size+4;pending_space=0;continue;}
            if(c=='\t'||c==' '){pending_space=1;continue;}
            int gw=width_of(c,size),spacew=width_of(' ',size);
            if(pending_space&&x>base_x){if(x+spacew+gw>content){align_line(out,line_begin,out->count,width);line_begin=out->count;y+=line_h;x=base_x+run_inset;line_h=size+4;}else x+=spacew;}
            pending_space=0;
            if(x+gw>content&&x>base_x){align_line(out,line_begin,out->count,width);line_begin=out->count;y+=line_h;x=base_x+run_inset;line_h=size+4;}
            LayoutGlyph*g=&out->glyphs[out->count++];g->codepoint=c;g->x=(int32_t)x;g->y=(int32_t)y;g->size=(uint8_t)size;g->color=r->style.color;g->bold=(uint8_t)(r->style.weight>=600);g->underline=r->style.underline;g->align=(uint8_t)r->style.align;x+=gw;if(size+4>line_h)line_h=size+4;
        }
    }
    align_line(out,line_begin,out->count,width);out->content_height=y+line_h+10;out->overflow=out->count>=LAYOUT_MAX_GLYPHS;
}
