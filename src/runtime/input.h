#ifndef WEB2PSP_INPUT_H
#define WEB2PSP_INPUT_H

#include <stddef.h>
#include <stdint.h>
#include <pspctrl.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INPUT_EVENT_QUEUE_CAPACITY 64
#define INPUT_BUTTON_NAME_MAX 16
#define INPUT_SCREEN_WIDTH 480
#define INPUT_SCREEN_HEIGHT 272

typedef enum {
    INPUT_EVENT_POINTER_MOVE = 1,
    INPUT_EVENT_POINTER_DOWN,
    INPUT_EVENT_POINTER_UP,
    INPUT_EVENT_BUTTON_DOWN,
    INPUT_EVENT_BUTTON_UP
} InputEventType;

typedef struct {
    InputEventType type;
    char button_name[INPUT_BUTTON_NAME_MAX];
    int16_t x;
    int16_t y;
    uint32_t buttons;
} InputEvent;

/* Initialize PSP controller sampling and clear queued/state data. */
int input_init(void);

/* Read one controller sample and enqueue raw PSP button and pointer events. */
int input_poll(void);

/* Pop the oldest event; returns 1 when populated, 0 when empty or out is NULL. */
int input_pop(InputEvent *out);

#ifdef __cplusplus
}
#endif
#endif
