#include <pspkernel.h>
#include <pspdisplay.h>
#include <stdint.h>
#include <string.h>
#include "html.h"
#include "layout.h"
#include "render.h"
#include "page_data.h"
#include "project_data.h"
#include "input.h"
#include "input_profile.h"
#include "audio.h"
#include "storage.h"
#include "project_bundle.h"
#include "js_runtime.h"
#include "page_loader.h"

PSP_MODULE_INFO("Web2PSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static HtmlDocument page_doc;
static TextLayout page_layout;
static ProjectBundle project_bundle;
static JsRuntime *js_runtime;
static char page_html_with_css[131072];
extern const unsigned char web2psp_project_bundle_start[];
extern const unsigned char web2psp_project_bundle_end[];
static volatile int exit_requested;
static int up_held, down_held;

static int exit_callback(int a,int b,void*c){(void)a;(void)b;(void)c;exit_requested=1;return 0;}
static int callback_thread(SceSize a,void*p){(void)a;(void)p;int id=sceKernelCreateCallback("Exit callback",exit_callback,NULL);if(id>=0)sceKernelRegisterExitCallback(id);sceKernelSleepThreadCB();return 0;}
static void setup_callbacks(void){int id=sceKernelCreateThread("callback_thread",callback_thread,0x11,0xFA0,0,0);if(id>=0)sceKernelStartThread(id,0,0);}

int main(void){
 int scroll=0,max_scroll;
 int page_loaded=0;
 size_t prepared_html_size=0;
 InputEvent event;
 InputProfile input_profile;
 setup_callbacks();
 storage_set_project_id(WEB2PSP_SAVE_ID);
 storage_init();
 audio_init();
 web2psp_configure_input(&input_profile);
 input_init(&input_profile);
 if(project_bundle_init(&project_bundle,web2psp_project_bundle_start,(size_t)(web2psp_project_bundle_end-web2psp_project_bundle_start))){
  js_runtime=js_runtime_create(&project_bundle);
  if(js_runtime){js_runtime_pump(js_runtime,(uint64_t)(sceKernelGetSystemTimeWide()/1000ULL));js_runtime_run_html(js_runtime,(const char*)web2psp_html,strlen((const char*)web2psp_html),"index.html");}
  if(project_page_load_css(&project_bundle,(const char*)web2psp_html,strlen((const char*)web2psp_html),page_html_with_css,sizeof(page_html_with_css)-1,&prepared_html_size)){
   page_html_with_css[prepared_html_size]=0;html_parse(page_html_with_css,&page_doc);page_loaded=1;
  }
 }
 if(!page_loaded)html_parse((const char*)web2psp_html,&page_doc);
 layout_document(&page_doc,&page_layout,480);
 renderer_init();
 if(js_runtime)renderer_set_canvas_pixels(js_runtime_canvas_pixels(js_runtime));
 max_scroll=page_layout.content_height-272;if(max_scroll<0)max_scroll=0;
 for(;;){
  input_poll();
  while(input_pop(&event)){
   if(js_runtime)js_runtime_dispatch_input(js_runtime,&event);
   if(event.type==INPUT_EVENT_KEY_DOWN){
    switch(event.key){
     case INPUT_KEY_UP:up_held=1;break;
     case INPUT_KEY_DOWN:down_held=1;break;
     case INPUT_KEY_PAGE_UP:scroll-=240;break;
     case INPUT_KEY_PAGE_DOWN:scroll+=240;break;
     case INPUT_KEY_ACTION:case INPUT_KEY_CANCEL:case INPUT_KEY_MENU:/* These are app/game controls; PSP HOME uses exit_callback. */break;
     default:break;
    }
   }else if(event.type==INPUT_EVENT_KEY_UP){
    if(event.key==INPUT_KEY_UP)up_held=0;
    if(event.key==INPUT_KEY_DOWN)down_held=0;
   }
  }
  if(js_runtime){char text_update[2048];js_runtime_pump(js_runtime,(uint64_t)(sceKernelGetSystemTimeWide()/1000ULL));if(js_runtime_take_text_update(js_runtime,text_update,sizeof(text_update))){html_parse(text_update,&page_doc);layout_document(&page_doc,&page_layout,480);max_scroll=page_layout.content_height-272;if(max_scroll<0)max_scroll=0;scroll=0;}}
  if(exit_requested)break;
  if(up_held)scroll-=4;
  if(down_held)scroll+=4;
  if(scroll<0)scroll=0;
  if(scroll>max_scroll)scroll=max_scroll;
  renderer_frame(&page_layout,scroll);
  sceKernelDelayThread(16667);
 }
 js_runtime_destroy(js_runtime);
 audio_shutdown();
 storage_flush();
 sceKernelExitGame();return 0;
}
