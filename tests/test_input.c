#include "input.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static SceCtrlData sample;
static InputEvent events[INPUT_EVENT_QUEUE_CAPACITY];
static size_t event_count;
int sceCtrlSetSamplingCycle(int x){(void)x;return 0;}
int sceCtrlSetSamplingMode(int x){(void)x;return 0;}
int sceCtrlReadBufferPositive(SceCtrlData*p,int n){(void)n;*p=sample;return 1;}

static void collect_events(void)
{
    InputEvent event;
    event_count=0;
    while(input_pop(&event)) {
        assert(event_count < INPUT_EVENT_QUEUE_CAPACITY);
        events[event_count++]=event;
    }
}

static int has(InputEventType type, const char *name, uint32_t buttons)
{
    for(size_t i=0;i<event_count;i++)
        if(events[i].type==type &&
           (name==NULL || !strcmp(events[i].button_name,name)) &&
           events[i].buttons==buttons) return 1;
    return 0;
}

int main(void)
{
    sample.Buttons=0; sample.Lx=128; sample.Ly=128;
    assert(input_init()==0);
    assert(input_poll()==0);
    collect_events();

    sample.Buttons=PSP_CTRL_CROSS;
    assert(input_poll()==0);
    collect_events();
    assert(has(INPUT_EVENT_BUTTON_DOWN,"cross",PSP_CTRL_CROSS));
    assert(has(INPUT_EVENT_POINTER_DOWN,NULL,PSP_CTRL_CROSS));
    sample.Buttons=PSP_CTRL_CROSS;
    assert(input_poll()==0);
    collect_events();
    assert(event_count==0);
    sample.Buttons=0;
    assert(input_poll()==0);
    collect_events();
    assert(has(INPUT_EVENT_BUTTON_UP,"cross",PSP_CTRL_CROSS));
    assert(has(INPUT_EVENT_POINTER_UP,NULL,0));

    sample.Buttons=PSP_CTRL_UP|PSP_CTRL_LTRIGGER|PSP_CTRL_RTRIGGER|PSP_CTRL_TRIANGLE|PSP_CTRL_CIRCLE|PSP_CTRL_SQUARE|PSP_CTRL_START|PSP_CTRL_SELECT|PSP_CTRL_LEFT|PSP_CTRL_RIGHT|PSP_CTRL_DOWN;
    assert(input_poll()==0);
    collect_events();
    assert(has(INPUT_EVENT_BUTTON_DOWN,"up",PSP_CTRL_UP));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"l",PSP_CTRL_LTRIGGER));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"r",PSP_CTRL_RTRIGGER));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"triangle",PSP_CTRL_TRIANGLE));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"circle",PSP_CTRL_CIRCLE));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"square",PSP_CTRL_SQUARE));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"start",PSP_CTRL_START));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"select",PSP_CTRL_SELECT));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"left",PSP_CTRL_LEFT));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"right",PSP_CTRL_RIGHT));
    assert(has(INPUT_EVENT_BUTTON_DOWN,"down",PSP_CTRL_DOWN));

    sample.Buttons=0; sample.Lx=255; sample.Ly=128;
    assert(input_poll()==0);
    collect_events();
    assert(has(INPUT_EVENT_POINTER_MOVE,NULL,0));
    puts("raw PSP input adapter tests passed");
    return 0;
}
