#include "harness/transmission.h"

void Transmission_PollShift(tTransmission_shift* shift, unsigned int buttons, int enabled,
    tTransmission_mode mode, int max_gear, float forward_speed) {
    unsigned int pressed = buttons & ~shift->previous_buttons;
    int next;

    if (!enabled || mode == eTransmission_arcade) {
        // Require release after entering a race, pausing, or changing the mode.
        shift->previous_buttons = kShiftUp | kShiftDown;
        return;
    }
    shift->previous_buttons = buttons;
    if (pressed != buttons || (pressed != kShiftUp && pressed != kShiftDown)) {
        return;
    }
    next = shift->selection + (pressed == kShiftUp ? 1 : -1);
    if (mode == eTransmission_automatic) {
        max_gear = 1;
    }
    if (next < -1 || next > max_gear) {
        return;
    }
    // Neutral is always available. Prevent selecting against the direction of travel above 1 m/s.
    if ((next < 0 && forward_speed > 1.f) || (shift->selection == 0 && next > 0 && forward_speed < -1.f)) {
        return;
    }
    shift->selection = next;
}

int Transmission_EngagedGear(tTransmission_mode mode, int selection, int current_gear) {
    if (mode == eTransmission_arcade || (mode == eTransmission_automatic && selection > 0 && current_gear > 0)) {
        return current_gear;
    }
    return selection;
}
