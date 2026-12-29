#include "controls.h"
#include <assert.h>

static void expect(struct control_state *s, enum control_key key, uint32_t at,
                   enum control_key owner, enum control_gesture gesture)
{
    struct control_event e = control_poll(s, key, at);
    assert(e.key == owner && e.gesture == gesture);
}

#define QUIET(key, at) expect(&s, key, at, KEY_NONE, GESTURE_NONE)
#define EVENT(key, at, owner, gesture) expect(&s, key, at, owner, gesture)

int main(void)
{
    struct control_state s = {0};
    QUIET(KEY_POWER, 0);
    QUIET(KEY_POWER, 1999);
    EVENT(KEY_POWER, 2000, KEY_POWER, GESTURE_HOLD);
    QUIET(KEY_POWER, 2010);
    QUIET(KEY_NONE, 2100);
    QUIET(KEY_POWER, 2200);
    EVENT(KEY_NONE, 2210, KEY_POWER, GESTURE_TAP);
    QUIET(KEY_PLAY, 2300);
    EVENT(KEY_NONE, 3300, KEY_PLAY, GESTURE_HOLD);
    QUIET(KEY_PLAY, 3400);
    EVENT(KEY_NONE, 3410, KEY_PLAY, GESTURE_TAP);

    QUIET(KEY_PREVIOUS, 3500);
    QUIET(KEY_NONE, 3510);
    QUIET(KEY_NONE, 3759);
    EVENT(KEY_NONE, 3760, KEY_PREVIOUS, GESTURE_TAP);
    QUIET(KEY_NEXT, 3800);
    QUIET(KEY_NONE, 3810);
    QUIET(KEY_NEXT, 3900);
    EVENT(KEY_NONE, 3910, KEY_NEXT, GESTURE_DOUBLE);
    QUIET(KEY_NONE, 4200);

    QUIET(KEY_PREVIOUS, 4300);
    QUIET(KEY_NONE, 4310);
    QUIET(KEY_PREVIOUS, 4400);
    EVENT(KEY_PREVIOUS, 4900, KEY_PREVIOUS, GESTURE_HOLD);
    QUIET(KEY_NONE, 4910);
    QUIET(KEY_NEXT, 5000);
    QUIET(KEY_NONE, 5010);
    EVENT(KEY_PLAY, 5020, KEY_NEXT, GESTURE_TAP);
    EVENT(KEY_NONE, 5030, KEY_PLAY, GESTURE_TAP);

    QUIET(KEY_NEXT, 5100);
    QUIET(KEY_POWER, 5200);
    QUIET(KEY_POWER, 7400);
    QUIET(KEY_NONE, 7500);

    s = (struct control_state){0};
    QUIET(KEY_PREVIOUS, UINT32_MAX - 30);
    QUIET(KEY_NONE, UINT32_MAX - 20);
    QUIET(KEY_PREVIOUS, 100);
    EVENT(KEY_NONE, 150, KEY_PREVIOUS, GESTURE_DOUBLE);
}
