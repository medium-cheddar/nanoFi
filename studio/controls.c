#include "controls.h"

#define DOUBLE_WINDOW_MS 250

static unsigned hold_ms(enum control_key key)
{
    if (key == KEY_POWER)
        return 2000;
    if (key == KEY_PLAY)
        return 1000;
    return 500;
}

struct control_event control_poll(struct control_state *state, enum control_key key, uint32_t now)
{
    struct control_event event = {0};
    if (state->suppress) {
        if (key == KEY_NONE)
            state->suppress = 0;
        return event;
    }

    enum control_key previous = state->down;
    if (previous && key && previous != key) {
        *state = (struct control_state){.suppress = 1};
        return event;
    }
    if (previous && !state->held && now - state->pressed_at >= hold_ms(previous)) {
        state->held = 1;
        state->pending = KEY_NONE;
        event = (struct control_event){previous, GESTURE_HOLD};
    }
    if (previous == key) {
        if (key == KEY_NONE && state->pending && now - state->released_at >= DOUBLE_WINDOW_MS) {
            event = (struct control_event){state->pending, GESTURE_TAP};
            state->pending = KEY_NONE;
        }
        return event;
    }

    state->down = key;
    if (key) {
        if (state->pending && (state->pending != key || now - state->released_at >= DOUBLE_WINDOW_MS)) {
            event = (struct control_event){state->pending, GESTURE_TAP};
            state->pending = KEY_NONE;
        }
        state->pressed_at = now;
        return event;
    }
    if (state->held) {
        state->held = 0;
        return event;
    }
    if (previous == KEY_POWER || previous == KEY_PLAY)
        return (struct control_event){previous, GESTURE_TAP};
    if (state->pending == previous) {
        state->pending = KEY_NONE;
        return (struct control_event){previous, GESTURE_DOUBLE};
    }
    state->pending = previous;
    state->released_at = now;
    return event;
}
