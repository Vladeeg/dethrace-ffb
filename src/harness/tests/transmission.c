#include "harness/transmission.h"
#include <stdio.h>
#include <stdlib.h>

static void Check(int actual, int expected, const char* message) {
    if (actual != expected) {
        fprintf(stderr, "%s: expected %d, got %d\n", message, expected, actual);
        exit(EXIT_FAILURE);
    }
}

static void Tap(tTransmission_shift* shift, unsigned int button, tTransmission_mode mode, float speed) {
    Transmission_PollShift(shift, 0, 1, mode, 5, speed);
    Transmission_PollShift(shift, button, 1, mode, 5, speed);
}

int main(void) {
    tTransmission_shift shift = { 0 };
    Tap(&shift, kShiftUp, eTransmission_arcade, 0.f);
    Check(shift.selection, 0, "arcade ignores sequential buttons");
    Check(Transmission_EngagedGear(eTransmission_arcade, 0, -1), -1, "arcade keeps stock gear logic");

    Tap(&shift, kShiftUp, eTransmission_automatic, 0.f);
    Check(shift.selection, 1, "automatic selects Drive from neutral");
    Tap(&shift, kShiftUp, eTransmission_automatic, 0.f);
    Check(shift.selection, 1, "automatic stops at Drive");
    Check(Transmission_EngagedGear(eTransmission_automatic, shift.selection, 0), 1, "Drive engages first from neutral");
    Check(Transmission_EngagedGear(eTransmission_automatic, shift.selection, 3), 3, "Drive lets the automatic retain third");
    Tap(&shift, kShiftDown, eTransmission_automatic, 8.f);
    Check(shift.selection, 0, "automatic allows neutral while moving");
    Tap(&shift, kShiftDown, eTransmission_automatic, 8.f);
    Check(shift.selection, 0, "cannot select reverse while traveling forward");
    Tap(&shift, kShiftDown, eTransmission_automatic, 0.f);
    Check(shift.selection, -1, "automatic selects reverse from neutral at rest");
    Check(Transmission_EngagedGear(eTransmission_automatic, shift.selection, 2), -1, "reverse is independent of the old gear");
    Tap(&shift, kShiftUp, eTransmission_automatic, -4.f);
    Check(shift.selection, 0, "neutral is available when reversing");
    Tap(&shift, kShiftUp, eTransmission_automatic, -4.f);
    Check(shift.selection, 0, "cannot select Drive when reversing too fast");

    Tap(&shift, kShiftUp, eTransmission_sequential, 0.f);
    Transmission_PollShift(&shift, kShiftUp, 1, eTransmission_sequential, 5, 0.f);
    Check(shift.selection, 1, "holding a paddle does not repeat the shift");
    Tap(&shift, kShiftUp, eTransmission_sequential, 0.f);
    Check(shift.selection, 2, "sequential selects the next ratio without a clutch");
    Check(Transmission_EngagedGear(eTransmission_sequential, shift.selection, 0), 2, "selected gear is kept even at rest");
    for (int i = 0; i < 10; ++i) {
        Tap(&shift, kShiftUp, eTransmission_sequential, 0.f);
    }
    Check(shift.selection, 5, "sequential respects the car's maximum gear");
    Tap(&shift, kShiftUp | kShiftDown, eTransmission_sequential, 0.f);
    Check(shift.selection, 5, "simultaneous directions are ignored");
    Transmission_PollShift(&shift, kShiftDown, 0, eTransmission_sequential, 5, 0.f);
    Transmission_PollShift(&shift, kShiftDown, 1, eTransmission_sequential, 5, 0.f);
    Check(shift.selection, 5, "held button through pause does not shift");
    Tap(&shift, kShiftDown, eTransmission_sequential, 0.f);
    Check(shift.selection, 4, "released paddle works after pause");
    for (int i = 0; i < 10; ++i) {
        Tap(&shift, kShiftDown, eTransmission_sequential, 0.f);
    }
    Check(shift.selection, -1, "sequential stops at reverse");
    puts("Transmission tests passed.");
    return EXIT_SUCCESS;
}
