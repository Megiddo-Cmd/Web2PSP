#include "input.h"

#include <string.h>

#define ANALOG_MAX 255
#define ANALOG_CENTER 128
#define DEFAULT_WIDTH 480
#define DEFAULT_HEIGHT 272

static InputProfile active_profile;
static InputEvent event_queue[INPUT_EVENT_QUEUE_CAPACITY];
static size_t queue_head;
static size_t queue_count;
static uint32_t previous_buttons;
static int pointer_x;
static int pointer_y;
static int previous_pointer_down;
static int initialized;
static int pointer_position_valid;
static uint8_t previous_analog_state;

typedef struct { uint32_t mask; const char *name; } PhysicalButton;
static const PhysicalButton physical_buttons[] = {
    {PSP_CTRL_SELECT, "select"}, {PSP_CTRL_START, "start"},
    {PSP_CTRL_UP, "up"}, {PSP_CTRL_RIGHT, "right"},
    {PSP_CTRL_DOWN, "down"}, {PSP_CTRL_LEFT, "left"},
    {PSP_CTRL_LTRIGGER, "l"}, {PSP_CTRL_RTRIGGER, "r"},
    {PSP_CTRL_TRIANGLE, "triangle"}, {PSP_CTRL_CIRCLE, "circle"},
    {PSP_CTRL_CROSS, "cross"}, {PSP_CTRL_SQUARE, "square"}
};

static void enqueue_event(InputEventType type, InputKey key, const char *key_name, int x, int y, uint32_t buttons)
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
    event->key = key;
    if (key_name != NULL) {
        size_t n = strlen(key_name);
        if (n >= INPUT_KEY_NAME_MAX) n = INPUT_KEY_NAME_MAX - 1;
        memcpy(event->key_name, key_name, n);
        event->key_name[n] = '\0';
    } else event->key_name[0] = '\0';
    event->x = (int16_t)x;
    event->y = (int16_t)y;
    event->buttons = buttons;
    ++queue_count;
}

void input_profile_default(InputProfile *profile, int screen_width, int screen_height)
{
    static const InputKeyBinding defaults[] = {
        { PSP_CTRL_START, INPUT_KEY_MENU, "Escape" },
        { PSP_CTRL_CROSS, INPUT_KEY_ACTION, "Enter" },
        { PSP_CTRL_CIRCLE, INPUT_KEY_CANCEL, "Escape" },
        { PSP_CTRL_SQUARE, INPUT_KEY_NONE, "x" },
        { PSP_CTRL_TRIANGLE, INPUT_KEY_NONE, "c" },
        { PSP_CTRL_UP, INPUT_KEY_UP, "ArrowUp" },
        { PSP_CTRL_DOWN, INPUT_KEY_DOWN, "ArrowDown" },
        { PSP_CTRL_LEFT, INPUT_KEY_LEFT, "ArrowLeft" },
        { PSP_CTRL_RIGHT, INPUT_KEY_RIGHT, "ArrowRight" },
        { PSP_CTRL_LTRIGGER, INPUT_KEY_PAGE_UP, "q" },
        { PSP_CTRL_RTRIGGER, INPUT_KEY_PAGE_DOWN, "e" },
        { PSP_CTRL_SELECT, INPUT_KEY_SELECT, "Tab" }
    };
    size_t i;
    if (profile == NULL) return;
    memset(profile, 0, sizeof(*profile));
    profile->binding_count = sizeof(defaults) / sizeof(defaults[0]);
    for (i = 0; i < profile->binding_count; ++i)
        profile->bindings[i] = defaults[i];
    profile->pointer_click_mask = PSP_CTRL_CROSS;
    profile->screen_width = screen_width > 0 ? screen_width : DEFAULT_WIDTH;
    profile->screen_height = screen_height > 0 ? screen_height : DEFAULT_HEIGHT;
    profile->analog_deadzone = 8;
    strcpy(profile->analog_up_key, "ArrowUp");
    strcpy(profile->analog_down_key, "ArrowDown");
    strcpy(profile->analog_left_key, "ArrowLeft");
    strcpy(profile->analog_right_key, "ArrowRight");
}

static void sanitize_profile(InputProfile *destination, const InputProfile *source)
{
    size_t i, count;
    InputProfile defaults;

    input_profile_default(&defaults, DEFAULT_WIDTH, DEFAULT_HEIGHT);
    *destination = source != NULL ? *source : defaults;
    if (destination->screen_width <= 0)
        destination->screen_width = DEFAULT_WIDTH;
    if (destination->screen_height <= 0)
        destination->screen_height = DEFAULT_HEIGHT;
    if (destination->screen_width > 32767)
        destination->screen_width = 32767;
    if (destination->screen_height > 32767)
        destination->screen_height = 32767;
    if (destination->analog_deadzone > 127)
        destination->analog_deadzone = 127;
    count = destination->binding_count;
    if (count > INPUT_MAX_KEY_BINDINGS)
        count = INPUT_MAX_KEY_BINDINGS;
    destination->binding_count = count;
    /* Ignore malformed/empty entries; compact the remaining bounded list. */
    for (i = 0; i < count;) {
        if (destination->bindings[i].button_mask == 0 ||
            destination->bindings[i].key < INPUT_KEY_NONE ||
            destination->bindings[i].key > INPUT_KEY_SELECT ||
            destination->bindings[i].key_name[INPUT_KEY_NAME_MAX - 1] != '\0' ||
            destination->bindings[i].key_name[0] == '\0') {
            size_t j;
            for (j = i + 1; j < count; ++j)
                destination->bindings[j - 1] = destination->bindings[j];
            --count;
            destination->binding_count = count;
        } else {
            ++i;
        }
    }
}

int input_init(const InputProfile *profile)
{
    sanitize_profile(&active_profile, profile);
    memset(event_queue, 0, sizeof(event_queue));
    queue_head = queue_count = 0;
    previous_buttons = 0;
    previous_analog_state = 0;
    pointer_x = active_profile.screen_width / 2;
    pointer_y = active_profile.screen_height / 2;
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
    int deadzone = active_profile.analog_deadzone;
    int new_x, new_y, pointer_down;

    /* Apply a simple radial deadzone, then map the stick's full range to
     * screen coordinates. PSP has no touchscreen: touch events are not emitted. */
    if (dx * dx + dy * dy <= deadzone * deadzone) {
        dx = 0;
        dy = 0;
    }
    new_x = (int)(((long)(int)pad->Lx * (active_profile.screen_width - 1)) / ANALOG_MAX);
    new_y = (int)(((long)(int)pad->Ly * (active_profile.screen_height - 1)) / ANALOG_MAX);
    if (dx == 0 && dy == 0) {
        new_x = pointer_x;
        new_y = pointer_y;
    }
    if (new_x < 0) new_x = 0;
    if (new_y < 0) new_y = 0;
    if (new_x >= active_profile.screen_width) new_x = active_profile.screen_width - 1;
    if (new_y >= active_profile.screen_height) new_y = active_profile.screen_height - 1;

    if (!pointer_position_valid || new_x != pointer_x || new_y != pointer_y) {
        pointer_x = new_x;
        pointer_y = new_y;
        pointer_position_valid = 1;
        enqueue_event(INPUT_EVENT_POINTER_MOVE, INPUT_KEY_NONE, NULL, pointer_x, pointer_y, 0);
    }
    pointer_down = active_profile.pointer_click_mask != 0 &&
                   (pad->Buttons & active_profile.pointer_click_mask) != 0;
    if (pointer_down != previous_pointer_down) {
        enqueue_event(pointer_down ? INPUT_EVENT_POINTER_DOWN : INPUT_EVENT_POINTER_UP,
                      INPUT_KEY_NONE, NULL, pointer_x, pointer_y, active_profile.pointer_click_mask);
        previous_pointer_down = pointer_down;
    }
}

static void poll_analog_keys(const SceCtrlData *pad)
{
    int dx = (int)pad->Lx - ANALOG_CENTER;
    int dy = (int)pad->Ly - ANALOG_CENTER;
    int dz = active_profile.analog_deadzone;
    uint8_t state = 0;
    static const uint8_t masks[4] = {1,2,4,8};
    const char *names[4] = {active_profile.analog_up_key, active_profile.analog_down_key,
                            active_profile.analog_left_key, active_profile.analog_right_key};
    const InputKey keys[4] = {INPUT_KEY_UP, INPUT_KEY_DOWN, INPUT_KEY_LEFT, INPUT_KEY_RIGHT};
    int i;
    if (dy < -dz) state |= 1;
    if (dy > dz) state |= 2;
    if (dx < -dz) state |= 4;
    if (dx > dz) state |= 8;
    for (i = 0; i < 4; ++i) {
        int was = (previous_analog_state & masks[i]) != 0;
        int now = (state & masks[i]) != 0;
        if (was != now && names[i][0] != '\0')
            enqueue_event(now ? INPUT_EVENT_KEY_DOWN : INPUT_EVENT_KEY_UP,
                          keys[i], names[i], pointer_x, pointer_y, 0);
    }
    previous_analog_state = state;
}

int input_poll(void)
{
    SceCtrlData pad;
    size_t i;
    if (!initialized)
        return -1;
    memset(&pad, 0, sizeof(pad));
    if (sceCtrlReadBufferPositive(&pad, 1) <= 0)
        return -2;

    for (i = 0; i < sizeof(physical_buttons) / sizeof(physical_buttons[0]); ++i) {
        uint32_t mask = physical_buttons[i].mask;
        uint32_t was_down = previous_buttons & mask;
        uint32_t is_down = pad.Buttons & mask;
        if ((was_down == 0) != (is_down == 0))
            enqueue_event(is_down ? INPUT_EVENT_BUTTON_DOWN : INPUT_EVENT_BUTTON_UP,
                          INPUT_KEY_NONE, physical_buttons[i].name,
                          pointer_x, pointer_y, mask);
    }

    for (i = 0; i < active_profile.binding_count; ++i) {
        uint32_t mask = active_profile.bindings[i].button_mask;
        InputKey key = active_profile.bindings[i].key;
        uint32_t was_down = previous_buttons & mask;
        uint32_t is_down = pad.Buttons & mask;
        if ((was_down == 0) != (is_down == 0))
            enqueue_event(is_down ? INPUT_EVENT_KEY_DOWN : INPUT_EVENT_KEY_UP,
                          key, active_profile.bindings[i].key_name, pointer_x, pointer_y, mask);
    }
    poll_analog_keys(&pad);
    poll_pointer(&pad);
    previous_buttons = pad.Buttons;
    return 0;
}

int input_pop(InputEvent *out)
{
    if (out == NULL || queue_count == 0)
        return 0;
    *out = event_queue[queue_head];
    queue_head = (queue_head + 1u) % INPUT_EVENT_QUEUE_CAPACITY;
    --queue_count;
    return 1;
}
