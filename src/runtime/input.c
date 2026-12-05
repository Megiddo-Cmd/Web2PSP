#include "input.h"

#include <string.h>

#define ANALOG_MAX 255
#define ANALOG_CENTER 128
#define ANALOG_DEADZONE 8

static InputEvent event_queue[INPUT_EVENT_QUEUE_CAPACITY];
static size_t queue_head;
static size_t queue_count;
static uint32_t previous_buttons;
static int pointer_x;
static int pointer_y;
static int previous_pointer_down;
static int initialized;
static int pointer_position_valid;

typedef struct { uint32_t mask; const char *name; } PhysicalButton;
static const PhysicalButton physical_buttons[] = {
    {PSP_CTRL_SELECT, "select"}, {PSP_CTRL_START, "start"},
    {PSP_CTRL_UP, "up"}, {PSP_CTRL_RIGHT, "right"},
    {PSP_CTRL_DOWN, "down"}, {PSP_CTRL_LEFT, "left"},
    {PSP_CTRL_LTRIGGER, "l"}, {PSP_CTRL_RTRIGGER, "r"},
    {PSP_CTRL_TRIANGLE, "triangle"}, {PSP_CTRL_CIRCLE, "circle"},
    {PSP_CTRL_CROSS, "cross"}, {PSP_CTRL_SQUARE, "square"}
};

static void enqueue_event(InputEventType type, const char *button_name,
                          int x, int y, uint32_t buttons)
{
    size_t index;
    InputEvent *event;

    /* Drop the oldest event on overflow so recent release/state changes survive. */
    if (queue_count == INPUT_EVENT_QUEUE_CAPACITY) {
        queue_head = (queue_head + 1u) % INPUT_EVENT_QUEUE_CAPACITY;
        --queue_count;
    }
    index = (queue_head + queue_count) % INPUT_EVENT_QUEUE_CAPACITY;
    event = &event_queue[index];
    event->type = type;
    if (button_name != NULL) {
        size_t n = strlen(button_name);
        if (n >= sizeof(event->button_name)) n = sizeof(event->button_name) - 1;
        memcpy(event->button_name, button_name, n);
        event->button_name[n] = '\0';
    } else event->button_name[0] = '\0';
    event->x = (int16_t)x;
    event->y = (int16_t)y;
    event->buttons = buttons;
    ++queue_count;
}

int input_init(void)
{
    memset(event_queue, 0, sizeof(event_queue));
    queue_head = queue_count = 0;
    previous_buttons = 0;
    pointer_x = INPUT_SCREEN_WIDTH / 2;
    pointer_y = INPUT_SCREEN_HEIGHT / 2;
    previous_pointer_down = 0;
    pointer_position_valid = 0;
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    initialized = 1;
    return 0;
}

static void poll_pointer(const SceCtrlData *pad)
{
    int dx = (int)pad->Lx - ANALOG_CENTER;
    int dy = (int)pad->Ly - ANALOG_CENTER;
    int new_x, new_y, pointer_down;

    /* The analog stick supplies pointer position; it is not converted to game keys. */
    new_x = (int)(((long)(int)pad->Lx * (INPUT_SCREEN_WIDTH - 1)) / ANALOG_MAX);
    new_y = (int)(((long)(int)pad->Ly * (INPUT_SCREEN_HEIGHT - 1)) / ANALOG_MAX);
    if (dx * dx + dy * dy <= ANALOG_DEADZONE * ANALOG_DEADZONE) {
        new_x = pointer_x;
        new_y = pointer_y;
    }
    if (new_x < 0) new_x = 0;
    if (new_y < 0) new_y = 0;
    if (new_x >= INPUT_SCREEN_WIDTH) new_x = INPUT_SCREEN_WIDTH - 1;
    if (new_y >= INPUT_SCREEN_HEIGHT) new_y = INPUT_SCREEN_HEIGHT - 1;

    if (!pointer_position_valid || new_x != pointer_x || new_y != pointer_y) {
        pointer_x = new_x;
        pointer_y = new_y;
        pointer_position_valid = 1;
        enqueue_event(INPUT_EVENT_POINTER_MOVE, NULL, pointer_x, pointer_y, 0);
    }
    pointer_down = (pad->Buttons & PSP_CTRL_CROSS) != 0;
    if (pointer_down != previous_pointer_down) {
        enqueue_event(pointer_down ? INPUT_EVENT_POINTER_DOWN : INPUT_EVENT_POINTER_UP,
                      NULL, pointer_x, pointer_y,
                      pointer_down ? PSP_CTRL_CROSS : 0);
        previous_pointer_down = pointer_down;
    }
}

int input_poll(void)
{
    SceCtrlData pad;
    size_t i;
    if (!initialized) return -1;
    memset(&pad, 0, sizeof(pad));
    if (sceCtrlReadBufferPositive(&pad, 1) <= 0) return -2;

    for (i = 0; i < sizeof(physical_buttons) / sizeof(physical_buttons[0]); ++i) {
        uint32_t mask = physical_buttons[i].mask;
        uint32_t was_down = previous_buttons & mask;
        uint32_t is_down = pad.Buttons & mask;
        if ((was_down == 0) != (is_down == 0))
            enqueue_event(is_down ? INPUT_EVENT_BUTTON_DOWN : INPUT_EVENT_BUTTON_UP,
                          physical_buttons[i].name, pointer_x, pointer_y, mask);
    }
    poll_pointer(&pad);
    previous_buttons = pad.Buttons;
    return 0;
}

int input_pop(InputEvent *out)
{
    if (out == NULL || queue_count == 0) return 0;
    *out = event_queue[queue_head];
    queue_head = (queue_head + 1u) % INPUT_EVENT_QUEUE_CAPACITY;
    --queue_count;
    return 1;
}
