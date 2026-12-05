#ifndef WEB2PSP_INPUT_H
#define WEB2PSP_INPUT_H

#include <stddef.h>
#include <stdint.h>
#include <pspctrl.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INPUT_EVENT_QUEUE_CAPACITY 64
#define INPUT_MAX_KEY_BINDINGS 16
#define INPUT_KEY_NAME_MAX 16 /* includes trailing NUL; UTF-8 string max is 15 bytes */

/* Optional native semantic action; key_name below carries the mapped web key. */
typedef enum {
    INPUT_KEY_NONE = 0,
    INPUT_KEY_MENU,
    INPUT_KEY_ACTION,
    INPUT_KEY_CANCEL,
    INPUT_KEY_UP,
    INPUT_KEY_DOWN,
    INPUT_KEY_LEFT,
    INPUT_KEY_RIGHT,
    INPUT_KEY_PAGE_UP,
    INPUT_KEY_PAGE_DOWN,
    INPUT_KEY_START,
    INPUT_KEY_SELECT
} InputKey;

typedef enum {
    INPUT_EVENT_KEY_DOWN = 1,
    INPUT_EVENT_KEY_UP,
    INPUT_EVENT_POINTER_MOVE,
    INPUT_EVENT_POINTER_DOWN,
    INPUT_EVENT_POINTER_UP,
    INPUT_EVENT_BUTTON_DOWN,
    INPUT_EVENT_BUTTON_UP
} InputEventType;

typedef struct {
    InputEventType type;
    InputKey key;             /* Optional native semantic, or NONE. */
    char key_name[INPUT_KEY_NAME_MAX]; /* Configured KeyboardEvent.key value on key edges. */
    int16_t x;                /* Pointer position in configured screen pixels. */
    int16_t y;
    uint32_t buttons;         /* PSP button mask; raw button events carry one physical bit. */
} InputEvent;

typedef struct {
    uint32_t button_mask;
    InputKey key;             /* Optional native semantic action. */
    char key_name[INPUT_KEY_NAME_MAX]; /* e.g. ArrowLeft, Enter, z, or Space as " " */
} InputKeyBinding;

typedef struct {
    InputKeyBinding bindings[INPUT_MAX_KEY_BINDINGS];
    size_t binding_count;
    uint32_t pointer_click_mask;
    int screen_width;
    int screen_height;
    uint8_t analog_deadzone;  /* Radius around center (0..127). */
    char analog_up_key[INPUT_KEY_NAME_MAX];
    char analog_down_key[INPUT_KEY_NAME_MAX];
    char analog_left_key[INPUT_KEY_NAME_MAX];
    char analog_right_key[INPUT_KEY_NAME_MAX];
} InputProfile;

/* Install default browser-key mappings and analog arrow-key mapping. */
void input_profile_default(InputProfile *profile, int screen_width, int screen_height);

/* Initialize controller sampling and clear queued/state data. A NULL profile
 * selects the default profile. Invalid dimensions/bindings are safely bounded. */
int input_init(const InputProfile *profile);

/* Read one SceCtrlData sample and enqueue mapped key-name down/up, analog
 * direction, and pointer-change events.
 * Returns 0 on success, negative for an invalid/uninitialized module. */
int input_poll(void);

/* Pop the oldest event; returns 1 when populated, 0 when empty or out is NULL. */
int input_pop(InputEvent *out);

#ifdef __cplusplus
}
#endif
#endif
