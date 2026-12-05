#include "html.h"
#include "layout.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 const char *src="<h1>한글 제목</h1><p style=\"font-size:24px;color:#336699;font-weight:bold;text-align:center;margin:3px;padding:2px\">긴 문장입니다. 긴 문장입니다. 긴 문장입니다. 긴 문장입니다. 긴 문장입니다.</p><ul><li>목록</li></ul><a href=\"#x\">링크</a><br>끝 &amp; &#xAC00;";
 HtmlDocument d;html_parse(src,&d);assert(d.count>5);int found_ko=0,found_bold=0,found_link=0;for(size_t i=0;i<d.count;i++){if(strstr(d.runs[i].text,"한글"))found_ko=1;if(d.runs[i].style.font_size==24&&d.runs[i].style.weight>=600&&d.runs[i].style.color==0xFF336699u&&d.runs[i].style.align==ALIGN_CENTER&&d.runs[i].style.margin==3&&d.runs[i].style.padding==2)found_bold=1;if(d.runs[i].style.underline)found_link=1;}assert(found_ko&&found_bold&&found_link);
 TextLayout l;layout_document(&d,&l,480);assert(l.count>0);assert(l.content_height>22);
 html_parse("<style>body{font-size:20px;color:#112233}.hot{font-weight:bold;color:#cc8800}#mid{text-align:center}</style><body><p class=\"hot\">class</p><p id=\"mid\">id</p></body>",&d);int found_class=0,found_id=0;for(size_t i=0;i<d.count;i++){if(!strcmp(d.runs[i].text,"class"))found_class=d.runs[i].style.weight==700&&d.runs[i].style.color==0xFFCC8800u&&d.runs[i].style.font_size==20;if(!strcmp(d.runs[i].text,"id"))found_id=d.runs[i].style.align==ALIGN_CENTER;}assert(found_class&&found_id);
 html_parse("<ol><li>one</li><li>two</li></ol><p><b>잘못된 마크업<div>중첩 < 끝",&d);assert(d.count>0);int numbered=0;for(size_t i=0;i<d.count;i++)if(!strcmp(d.runs[i].text,"1. "))numbered=1;assert(numbered);
 html_parse("<p>Default color</p>",&d);assert(d.count>0&&d.runs[0].style.color==0xFF202830u);
 char longtext[6000];size_t at=0;while(at+3<sizeof(longtext)-1){memcpy(longtext+at,"\xEA\xB0\x80",3);at+=3;}longtext[at]=0;html_parse(longtext,&d);assert(d.count>1);assert(strlen(d.runs[0].text)<HTML_TEXT_CAP);layout_document(&d,&l,480);assert(l.content_height>272);
 for(size_t i=0;i<HTML_MAX_RUNS-1;i++){d.runs[i].line_break=1;d.runs[i].block=1;d.runs[i].text[0]=0;d.runs[i].style.font_size=18;}d.count=HTML_MAX_RUNS-1;d.runs[d.count-1].text[0]='X';d.runs[d.count-1].text[1]=0;d.runs[d.count-1].line_break=0;layout_document(&d,&l,480);assert(l.content_height>32767);assert(l.glyphs[l.count-1].y>32767);
 html_parse("<p>😀 👨‍👩‍👧 👍🏽 🇰🇷</p>",&d);layout_document(&d,&l,480);assert(l.count==4);assert(l.glyphs[0].codepoint==0xFFD4Cu);for(size_t i=0;i<l.count;i++)assert(l.glyphs[i].codepoint>=0xF0000u&&l.glyphs[i].codepoint<=0xFFFFDu);
 puts("HTML parser/layout tests passed");return 0;
}
