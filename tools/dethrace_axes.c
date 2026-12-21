#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char* argv[]) {
    int result = 0;
    int count;

    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "Could not initialize SDL2 joystick input: %s\n", SDL_GetError());
        return 1;
    }
    count = SDL_NumJoysticks();
    if (argc == 1) {
        for (int i = 0; i < count; ++i) {
            const char* name = SDL_JoystickNameForIndex(i);
            SDL_Joystick* joystick = SDL_JoystickOpen(i);
            printf("%d: %s", i, name != NULL ? name : "(unknown)");
            if (joystick != NULL) {
                printf(" (%d axes)\n", SDL_JoystickNumAxes(joystick));
                SDL_JoystickClose(joystick);
            } else {
                printf(" (could not open: %s)\n", SDL_GetError());
            }
        }
        if (count <= 0) {
            puts("No SDL2 joysticks found.");
        } else {
            puts("Run dethrace_axes <device index> to monitor its axes.");
        }
    } else {
        char* end;
        long index = strtol(argv[1], &end, 10);
        if (argc != 2 || end == argv[1] || *end != '\0' || index < 0 || index >= count) {
            fprintf(stderr, "Usage: dethrace_axes [device index]. Run without arguments to list devices.\n");
            result = 1;
        } else {
            SDL_Joystick* joystick = SDL_JoystickOpen((int)index);
            if (joystick == NULL) {
                fprintf(stderr, "Could not open device: %s\n", SDL_GetError());
                result = 1;
            } else {
                int axes = SDL_JoystickNumAxes(joystick);
                puts("Move each control separately. Values are current SDL2 readings. Ctrl+C to exit.");
                while (SDL_JoystickGetAttached(joystick)) {
                    SDL_JoystickUpdate();
                    for (int i = 0; i < axes; ++i) {
                        Sint16 initial;
                        if (SDL_JoystickGetAxisInitialState(joystick, i, &initial)) {
                            printf("%d:%6d  ", i, SDL_JoystickGetAxis(joystick, i));
                        } else {
                            printf("%d:   n/a  ", i);
                        }
                    }
                    putchar('\n');
                    fflush(stdout);
                    SDL_Delay(300);
                }
                puts("Device disconnected.");
                SDL_JoystickClose(joystick);
            }
        }
    }
    SDL_Quit();
    return result;
}
