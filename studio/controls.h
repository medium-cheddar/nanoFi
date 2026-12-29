#ifndef NANOFI_CONTROLS_H
#define NANOFI_CONTROLS_H

#include <stdint.h>

enum control_key {
    KEY_NONE, KEY_POWER, KEY_PLAY, KEY_PREVIOUS, KEY_NEXT
};

enum control_gesture {
    GESTURE_NONE, GESTURE_TAP, GESTURE_HOLD, GESTURE_DOUBLE
};

struct control_state {
    uint32_t pressed_at;
    uint32_t released_at;
    uint8_t down;
    uint8_t pending;
    uint8_t held;
    uint8_t suppress;
};

struct control_event {
    enum control_key key;
    enum control_gesture gesture;
};

/* Feed debounced, exclusive keys and a wrapping millisecond clock. Reset the
 * state on context changes. Stock recovery and reset handling takes priority. */
struct control_event control_poll(struct control_state *state, enum control_key key, uint32_t now);

#endif
