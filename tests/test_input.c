#include "input.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static SceCtrlData sample;
int sceCtrlSetSamplingCycle(int x){(void)x;return 0;}
int sceCtrlSetSamplingMode(int x){(void)x;return 0;}
int sceCtrlReadBufferPositive(SceCtrlData*p,int n){(void)n;*p=sample;return 1;}
static int has(InputEventType t,InputKey key,const char*name){InputEvent e;while(input_pop(&e))if(e.type==t&&e.key==key&&(name==NULL||!strcmp(e.key_name,name)))return 1;return 0;}
int main(void){InputEvent e;InputProfile p;sample.Buttons=0;sample.Lx=128;sample.Ly=128;assert(input_init(NULL)==0);assert(input_poll()==0);while(input_pop(&e)){}
 sample.Buttons=PSP_CTRL_CROSS;assert(input_poll()==0);assert(has(INPUT_EVENT_BUTTON_DOWN,INPUT_KEY_NONE,"cross"));assert(has(INPUT_EVENT_KEY_DOWN,INPUT_KEY_ACTION,"Enter"));sample.Buttons=PSP_CTRL_CROSS;assert(input_poll()==0);assert(!has(INPUT_EVENT_KEY_DOWN,INPUT_KEY_ACTION,NULL));sample.Buttons=0;assert(input_poll()==0);assert(has(INPUT_EVENT_BUTTON_UP,INPUT_KEY_NONE,"cross"));assert(has(INPUT_EVENT_KEY_UP,INPUT_KEY_ACTION,"Enter"));
 sample.Buttons=PSP_CTRL_SQUARE|PSP_CTRL_TRIANGLE;assert(input_poll()==0);assert(has(INPUT_EVENT_KEY_DOWN,INPUT_KEY_NONE,"x"));assert(has(INPUT_EVENT_KEY_DOWN,INPUT_KEY_NONE,"c"));
 input_profile_default(&p,480,272);p.binding_count=1;p.bindings[0].button_mask=PSP_CTRL_RIGHT;p.bindings[0].key=INPUT_KEY_RIGHT;strcpy(p.bindings[0].key_name,"ArrowRight");assert(input_init(&p)==0);sample.Buttons=PSP_CTRL_CROSS;sample.Lx=128;sample.Ly=128;assert(input_poll()==0);assert(has(INPUT_EVENT_BUTTON_DOWN,INPUT_KEY_NONE,"cross"));assert(!has(INPUT_EVENT_KEY_DOWN,INPUT_KEY_NONE,"cross"));sample.Buttons=0;assert(input_poll()==0);assert(has(INPUT_EVENT_BUTTON_UP,INPUT_KEY_NONE,"cross"));sample.Buttons=PSP_CTRL_RIGHT;assert(input_poll()==0);assert(has(INPUT_EVENT_BUTTON_DOWN,INPUT_KEY_NONE,"right"));assert(has(INPUT_EVENT_KEY_DOWN,INPUT_KEY_RIGHT,"ArrowRight"));
 sample.Buttons=0;sample.Lx=255;assert(input_poll()==0);assert(has(INPUT_EVENT_KEY_DOWN,INPUT_KEY_RIGHT,"ArrowRight"));sample.Lx=128;assert(input_poll()==0);assert(has(INPUT_EVENT_KEY_UP,INPUT_KEY_RIGHT,"ArrowRight"));
 puts("input adapter tests passed");return 0;}
