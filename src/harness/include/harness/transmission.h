#ifndef DETHRACE_TRANSMISSION_H
#define DETHRACE_TRANSMISSION_H

typedef enum tTransmission_mode {
    eTransmission_arcade,
    eTransmission_automatic,
    eTransmission_sequential,
    eTransmission_count,
} tTransmission_mode;

enum { kShiftUp = 1, kShiftDown = 2 };

typedef struct tTransmission_shift {
    int selection; // -1 reverse, 0 neutral, 1 drive in automatic, 1..max in sequential
    unsigned int previous_buttons;
} tTransmission_shift;

void Transmission_PollShift(tTransmission_shift* shift, unsigned int buttons, int enabled,
    tTransmission_mode mode, int max_gear, float forward_speed);
int Transmission_EngagedGear(tTransmission_mode mode, int selection, int current_gear);

#endif
