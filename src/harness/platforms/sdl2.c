#include <SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "harness.h"
#include "harness/config.h"
#include "harness/hooks.h"
#include "harness/os.h"
#include "harness/trace.h"
#include "sdl2_scancode_map.h"
#include "sdl2_syms.h"

SDL_COMPILE_TIME_ASSERT(sdl2_platform_requires_SDL2, SDL_MAJOR_VERSION == 2);

static SDL_Window* window;
static struct {
    SDL_Joystick* joystick;
    int pedal_armed;
} wheel_inputs[eWheel_control_count];
static int joystick_initialized;
static int haptic_initialized;
static SDL_JoystickID wheel_device_index_ids[256];
static struct {
    SDL_Joystick* joystick;
    int armed;
} wheel_buttons[kWheelButtonCount];

static struct {
    SDL_Joystick* joystick;
    int axes;
    int rest[256];
    int buttons;
    int hats;
    Uint8 held_buttons[256];
    Uint8 held_hats[256];
} *capture_devices;
static int capture_count;
static int capture_interrupted;

static struct {
    SDL_Haptic* device;
    SDL_HapticEffect effect;
    int id;
    int playing;
    Uint32 last_write;
    Uint32 last_start;
    Uint32 last_clip;
    int clip_seen;
    int wall_active;
    float last_damping;
    int have_steering_sample;
    float last_steering_angle;
    Uint32 last_steering_time;
    // Published by the game thread; the timer never reads game state or polls input.
    tWheel_ffb_ramp road;
    int active;
    Uint32 last_feed;
    Uint32 next_tick;
    unsigned int tick_fraction;
    int raw;
    float angle;
    float speed;
    float damping;
    float wall;
    int use_soft_lock;
    int lock_degrees;
    int wall_degrees;
    int gain;
    int invert;
    int telemetry;
    unsigned int rate_hz;
} wheel_ffb;
static SDL_mutex* wheel_ffb_mutex;
static SDL_TimerID wheel_ffb_timer;
static FILE* wheel_output_log;
static int wheel_output_log_attempted;

enum {
    kFFB_update_ms = 16,
    kFFB_refresh_ms = 30,
    kFFB_effect_ms = 70,
    kFFB_velocity_max_sample_ms = 50,
    kFFB_feed_timeout_ms = 60,
    kFFB_idle_poll_ms = 10,
};

static SDL_Renderer* renderer;
static SDL_Texture* screen_texture;
static br_uint_32 converted_palette[256];
static br_pixelmap* last_screen_src;

static SDL_GLContext* gl_context;

static int render_width, render_height;

static Uint32 last_frame_time;

static void (*gKeyHandler_func)(void);

// 32 bytes, 1 bit per key. Matches dos executable behavior
static br_uint_32 key_state[8];

static struct {
    int x, y;
    float scale_x, scale_y;
} viewport;

// Callbacks back into original game code
extern void QuitGame(void);
extern br_pixelmap* gBack_screen;

#ifdef DETHRACE_SDL_DYNAMIC
#ifdef _WIN32
static const char* const possible_locations[] = {
    "SDL2.dll",
};
#elif defined(__APPLE__)
#define SHARED_OBJECT_NAME "libSDL2"
#define SDL2_LIBNAME "libSDL2.dylib"
#define SDL2_FRAMEWORK "SDL2.framework/Versions/A/SDL2"
static const char* const possible_locations[] = {
    "@loader_path/" SDL2_LIBNAME,                     /* MyApp.app/Contents/MacOS/libSDL2_dylib */
    "@loader_path/../Frameworks/" SDL2_FRAMEWORK,     /* MyApp.app/Contents/Frameworks/SDL2_framework */
    "@executable_path/" SDL2_LIBNAME,                 /* MyApp.app/Contents/MacOS/libSDL2_dylib */
    "@executable_path/../Frameworks/" SDL2_FRAMEWORK, /* MyApp.app/Contents/Frameworks/SDL2_framework */
    "/Library/Frameworks/" SDL2_FRAMEWORK,            /* /Library/Frameworks/SDL2_framework */
    SDL2_LIBNAME                                      /* oh well, anywhere the system can see the .dylib (/usr/local/lib or whatever) */
};
#else
#include "elfdlopennote.h"
#ifdef ELF_NOTE_DLOPEN
ELF_NOTE_DLOPEN(
    "SDL2",
    "Platform-specific operations such as creating windows and handling events",
    ELF_NOTE_DLOPEN_PRIORITY_SUGGESTED,
    "libSDL2-2.0.so.0",
    "libSDL2-2.0.so");
#endif
static const char* const possible_locations[] = {
    "libSDL2-2.0.so.0",
    "libSDL2-2.0.so",
};
#endif

static void* sdl2_so;
#endif

#define SDL_NAME "SDL2"
#define OBJECT_NAME sdl2_so
#define SYMBOL_PREFIX SDL2_
#define FOREACH_SDLX_SYM FOREACH_SDL2_SYM

#include "sdl_dyn_common.h"

static void calculate_viewport(int window_width, int window_height) {
    int vp_width, vp_height;
    float target_aspect_ratio;
    float aspect_ratio;

    aspect_ratio = (float)window_width / window_height;
    target_aspect_ratio = (float)gBack_screen->width / gBack_screen->height;

    vp_width = window_width;
    vp_height = window_height;
    if (aspect_ratio != target_aspect_ratio) {
        if (aspect_ratio > target_aspect_ratio) {
            vp_width = window_height * target_aspect_ratio + .5f;
        } else {
            vp_height = window_width / target_aspect_ratio + .5f;
        }
    }
    viewport.x = (window_width - vp_width) / 2;
    viewport.y = (window_height - vp_height) / 2;
    viewport.scale_x = (float)vp_width / gBack_screen->width;
    viewport.scale_y = (float)vp_height / gBack_screen->height;
}

static int SDL2_Harness_SetWindowPos(void* hWnd, int x, int y, int nWidth, int nHeight) {
    // SDL_SetWindowPosition(hWnd, x, y);
    if (nWidth == 320 && nHeight == 200) {
        nWidth = 640;
        nHeight = 400;
    }
    SDL2_SetWindowSize(hWnd, nWidth, nHeight);
    return 0;
}

static void SDL2_LockWheelFFB(void) {
    if (wheel_ffb_mutex != NULL) {
        SDL2_LockMutex(wheel_ffb_mutex);
    }
}

static void SDL2_UnlockWheelFFB(void) {
    if (wheel_ffb_mutex != NULL) {
        SDL2_UnlockMutex(wheel_ffb_mutex);
    }
}

// All effect and device operations are serialized with the timer callback.
static void SDL2_CloseWheelFFBLocked(void) {
    if (wheel_ffb.device != NULL) {
        if (wheel_ffb.id >= 0) {
            if (wheel_ffb.playing) {
                SDL2_HapticStopEffect(wheel_ffb.device, wheel_ffb.id);
            }
            SDL2_HapticDestroyEffect(wheel_ffb.device, wheel_ffb.id);
        }
        SDL2_HapticClose(wheel_ffb.device);
    }
    memset(&wheel_ffb, 0, sizeof(wheel_ffb));
    wheel_ffb.id = -1;
}

static void SDL2_CloseWheelFFB(void) {
    SDL2_LockWheelFFB();
    SDL2_CloseWheelFFBLocked();
    SDL2_UnlockWheelFFB();
}

static void SDL2_StopWheelEffect(void) {
    if (wheel_ffb.playing && SDL2_HapticStopEffect(wheel_ffb.device, wheel_ffb.id) < 0) {
        LOG_WARN2("Could not stop wheel FFB; closing device: %s", SDL2_GetError());
        SDL2_CloseWheelFFBLocked();
    }
    wheel_ffb.playing = 0;
    wheel_ffb.wall_active = 0;
    wheel_ffb.last_damping = 0.f;
}

static void SDL2_OpenWheelOutputLog(void) {
    char path[MAX_PATH + sizeof("wheel-ffb-output.csv")];
    if (!wheel_ffb.telemetry || wheel_output_log_attempted) {
        return;
    }
    wheel_output_log_attempted = 1;
    if (OS_GetPrefPath(path, "dethrace") == 0) {
        strcat(path, "wheel-ffb-output.csv");
        wheel_output_log = fopen(path, "w");
    }
    if (wheel_output_log == NULL) {
        LOG_WARN("Could not open wheel-ffb-output.csv in the preferences directory");
        return;
    }
    fputs("game_ticks_ms,steering_raw,wheel_deg,wheel_deg_s,model_torque,column_damping,"
        "soft_lock,command_level,event,drive_gain,ffb_response,road_torque,interpolation_hz\n", wheel_output_log);
}

static void SDL2_LogWheelOutput(Uint32 now, float road, float damping, float wall, int level, const char* event) {
    if (wheel_ffb.telemetry && wheel_output_log != NULL) {
        fprintf(wheel_output_log, "%lu,%d,%.5f,%.4f,%.6f,%.6f,%.6f,%d,%s,%d,linear,%.6f,%u\n",
            (unsigned long)now, wheel_ffb.raw, wheel_ffb.angle, wheel_ffb.speed, wheel_ffb.road.target, damping, wall,
            level, event, wheel_ffb.gain, road, wheel_ffb.rate_hz);
    }
}

static void SDL2_StopWheelFFBLocked(const char* event) {
    int was_playing = wheel_ffb.playing;
    SDL2_StopWheelEffect();
    if (was_playing) {
        SDL2_LogWheelOutput(SDL2_GetTicks(), 0.f, 0.f, 0.f, 0, event);
    }
    wheel_ffb.active = 0;
    wheel_ffb.have_steering_sample = 0;
    wheel_ffb.clip_seen = 0;
}

static void SDL2_StopWheelFFB(void) {
    SDL2_LockWheelFFB();
    SDL2_StopWheelFFBLocked("stop_inactive");
    SDL2_UnlockWheelFFB();
}

static Uint32 SDLCALL SDL2_WheelFFBTimer(Uint32 interval, void* data);

static void SDL2_OpenWheelFFBLocked(SDL_Joystick* joystick, const char* name) {
    if (!haptic_initialized || !harness_game_config.wheel_ffb_enabled) {
        return;
    }
    wheel_ffb.id = -1;
    wheel_ffb.device = SDL2_HapticOpenFromJoystick(joystick);
    if (wheel_ffb.device == NULL) {
        LOG_WARN3("Wheel FFB unavailable for %s: %s", name, SDL2_GetError());
        return;
    }
    if (!(SDL2_HapticQuery(wheel_ffb.device) & SDL_HAPTIC_CONSTANT)) {
        LOG_WARN2("Wheel FFB unavailable: %s does not expose SDL_HAPTIC_CONSTANT", name);
        SDL2_CloseWheelFFBLocked();
        return;
    }
    wheel_ffb.effect.type = SDL_HAPTIC_CONSTANT;
    wheel_ffb.effect.constant.direction.type = SDL_HAPTIC_STEERING_AXIS;
    // A finite effect expires even when the game hangs or no longer feeds physics updates.
    wheel_ffb.effect.constant.length = kFFB_effect_ms;
    wheel_ffb.id = SDL2_HapticNewEffect(wheel_ffb.device, &wheel_ffb.effect);
    if (wheel_ffb.id < 0) {
        wheel_ffb.effect.constant.direction.type = SDL_HAPTIC_CARTESIAN;
        wheel_ffb.effect.constant.direction.dir[0] = 1;
        wheel_ffb.id = SDL2_HapticNewEffect(wheel_ffb.device, &wheel_ffb.effect);
    }
    if (wheel_ffb.id < 0) {
        LOG_WARN2("Could not create constant wheel FFB effect: %s", SDL2_GetError());
        SDL2_CloseWheelFFBLocked();
        return;
    }
    wheel_ffb.gain = harness_game_config.wheel_ffb_gain;
    wheel_ffb.invert = harness_game_config.wheel_ffb_invert;
    wheel_ffb.telemetry = harness_game_config.wheel_ffb_telemetry;
    wheel_ffb.lock_degrees = harness_game_config.wheel_lock_degrees;
    wheel_ffb.wall_degrees = harness_game_config.wheel_soft_lock_wall_degrees;
    wheel_ffb.use_soft_lock = harness_game_config.wheel_soft_lock && harness_game_config.wheel_soft_lock_gain > 0
        && wheel_ffb.lock_degrees < harness_game_config.wheel_rotation_degrees;
    wheel_ffb.rate_hz = harness_game_config.wheel_ffb_interpolation_hz;
    if (wheel_ffb.rate_hz > kWheelFFBBaseHz && wheel_ffb_mutex != NULL && wheel_ffb_timer == 0
        && SDL2_InitSubSystem(SDL_INIT_TIMER) == 0) {
        wheel_ffb_timer = SDL2_AddTimer(kFFB_idle_poll_ms, SDL2_WheelFFBTimer, NULL);
    }
    if (wheel_ffb.rate_hz > kWheelFFBBaseHz && wheel_ffb_timer == 0) {
        LOG_WARN("Wheel FFB timer unavailable; using direct road samples");
        wheel_ffb.rate_hz = kWheelFFBBaseHz;
    }
    LOG_INFO3("Wheel FFB ready: %s (steering column, gain %d%%)", name, wheel_ffb.gain);
    LOG_INFO2("Wheel FFB response: Linear (interpolation %u Hz)", wheel_ffb.rate_hz);
    if (harness_game_config.wheel_soft_lock && harness_game_config.wheel_soft_lock_gain > 0
        && harness_game_config.wheel_ffb_gain > 0) {
        if (harness_game_config.wheel_lock_degrees < harness_game_config.wheel_rotation_degrees) {
            int gain = harness_game_config.wheel_soft_lock_gain;
            if (gain > kWheelSoftLockMaxGain) {
                LOG_WARN3("Wheel soft lock gain %d%% limited to %d%% in the software stop", gain, kWheelSoftLockMaxGain);
                gain = kWheelSoftLockMaxGain;
            }
            LOG_INFO("Wheel soft lock: %d degrees total, %d-degree wall, gain %d%%",
                harness_game_config.wheel_lock_degrees, harness_game_config.wheel_soft_lock_wall_degrees, gain);
        } else {
            LOG_INFO("Wheel soft lock needs SteeringLockDegrees below RotationDegrees");
        }
    }
}

static float SDL2_WheelSteeringSpeed(float angle, Uint32 now) {
    Uint32 elapsed = now - wheel_ffb.last_steering_time;
    float speed = 0.f;
    if (wheel_ffb.have_steering_sample) {
        if (elapsed == 0) {
            return 0.f;
        }
        if (elapsed <= kFFB_velocity_max_sample_ms) {
            // Do not low-pass this direction check: stale outward velocity can energize a rebound.
            speed = (angle - wheel_ffb.last_steering_angle) * 1000.f / elapsed;
        }
    }
    wheel_ffb.have_steering_sample = 1;
    wheel_ffb.last_steering_angle = angle;
    wheel_ffb.last_steering_time = now;
    return speed;
}

static int SDL2_GetWheelFFBStatus(int* level, int* clipped) {
    SDL_Joystick* joystick = wheel_inputs[eWheel_steering].joystick;
    Uint32 now;
    if (!harness_game_config.wheel_ffb_enabled || window == NULL || !(SDL2_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)
        || joystick == NULL || !SDL2_JoystickGetAttached(joystick)) {
        return 0;
    }
    SDL2_LockWheelFFB();
    if (wheel_ffb.device == NULL) {
        SDL2_UnlockWheelFFB();
        return 0;
    }
    now = SDL2_GetTicks();
    *level = wheel_ffb.playing && now - wheel_ffb.last_start < kFFB_effect_ms ? wheel_ffb.effect.constant.level : 0;
    *clipped = wheel_ffb.clip_seen && now - wheel_ffb.last_clip < 400;
    SDL2_UnlockWheelFFB();
    return 1;
}

static void SDL2_WriteWheelForce(Uint32 now) {
    float road = Wheel_FFBRampValue(&wheel_ffb.road, now);
    int motion_fresh = now - wheel_ffb.last_feed <= kFFB_velocity_max_sample_ms;
    float damping = motion_fresh ? wheel_ffb.damping : 0.f;
    float wall = motion_fresh ? wheel_ffb.wall : 0.f;
    if (now - wheel_ffb.last_start >= kFFB_effect_ms) {
        wheel_ffb.playing = 0;
    }
    float combined = road + damping;
    if (combined < -1.f || combined > 1.f) {
        combined = combined < 0.f ? -1.f : 1.f;
        wheel_ffb.last_clip = now;
        wheel_ffb.clip_seen = 1;
    }
    if (wheel_ffb.use_soft_lock && motion_fresh) {
        combined = Wheel_MixSoftLock(combined, wall, wheel_ffb.angle, wheel_ffb.lock_degrees, wheel_ffb.wall_degrees);
    }
    Sint16 level = (Sint16)Wheel_ForceLevel(combined, 100, wheel_ffb.invert);
    int updated = level != wheel_ffb.effect.constant.level;
    int starting = !wheel_ffb.playing;
    int refreshing = !starting && now - wheel_ffb.last_start >= kFFB_refresh_ms;
    if (level == 0) {
        // Keep tracking angle even when the motor is idle between the stops.
        SDL2_StopWheelEffect();
        SDL2_LogWheelOutput(now, road, damping, wall, 0, starting ? "idle" : "stop_zero");
        return;
    }
    if (updated) {
        wheel_ffb.effect.constant.level = level;
        if (SDL2_HapticUpdateEffect(wheel_ffb.device, wheel_ffb.id, &wheel_ffb.effect) < 0) {
            LOG_WARN2("Wheel FFB update failed; disabling FFB: %s", SDL2_GetError());
            SDL2_CloseWheelFFBLocked();
            return;
        }
    }
    if (starting || refreshing) {
        if (SDL2_HapticRunEffect(wheel_ffb.device, wheel_ffb.id, 1) < 0) {
            LOG_WARN2("Wheel FFB playback failed; disabling FFB: %s", SDL2_GetError());
            SDL2_CloseWheelFFBLocked();
            return;
        }
        wheel_ffb.last_start = now;
        wheel_ffb.playing = 1;
    }
    wheel_ffb.last_write = now;
    wheel_ffb.wall_active = wall != 0.f;
    wheel_ffb.last_damping = damping;
    SDL2_LogWheelOutput(now, road, damping, wall, level,
        starting ? "start" : refreshing ? (updated ? "update_refresh" : "refresh") : updated ? "update" : "hold");
}

static Uint32 SDLCALL SDL2_WheelFFBTimer(Uint32 interval, void* data) {
    Uint32 entered = SDL2_GetTicks();
    Uint32 delay = kFFB_idle_poll_ms;
    SDL2_LockWheelFFB();
    if (wheel_ffb.active && wheel_ffb.rate_hz > kWheelFFBBaseHz) {
        Uint32 now = SDL2_GetTicks();
        if (now - wheel_ffb.last_feed >= kFFB_feed_timeout_ms) {
            SDL2_StopWheelFFBLocked("stop_timeout");
        } else {
            int due = SDL_TICKS_PASSED(now, wheel_ffb.next_tick);
            // Skip missed deadlines instead of sending several commands all at once.
            while (SDL_TICKS_PASSED(now, wheel_ffb.next_tick)) {
                wheel_ffb.next_tick += Wheel_FFBIntervalMs(wheel_ffb.rate_hz, &wheel_ffb.tick_fraction);
            }
            delay = wheel_ffb.next_tick - entered;
            if (due) {
                SDL2_WriteWheelForce(now);
            }
        }
    }
    SDL2_UnlockWheelFFB();
    return delay;
}

static void SDL2_Harness_SetWheelTorque(float torque, float damping, unsigned int step_ms, int road_clipped, int active) {
    SDL_Joystick* joystick = wheel_inputs[eWheel_steering].joystick;
    const tHarness_game_config* config = &harness_game_config;
    SDL2_LockWheelFFB();
    if (wheel_ffb.device == NULL) {
        SDL2_UnlockWheelFFB();
        return;
    }
    if (!active || !config->wheel_ffb_enabled || wheel_ffb.gain == 0 || window == NULL || !(SDL2_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)
        || joystick == NULL || !SDL2_JoystickGetAttached(joystick)) {
        SDL2_StopWheelFFBLocked("stop_inactive");
        SDL2_UnlockWheelFFB();
        return;
    }
    SDL2_OpenWheelOutputLog();
    Uint32 now = SDL2_GetTicks();
    int interpolate = wheel_ffb.rate_hz > kWheelFFBBaseHz;
    int starting = !wheel_ffb.active;
    if (starting || !interpolate || (step_ms != 0 && torque != wheel_ffb.road.target)) {
        Wheel_FFBRampTo(&wheel_ffb.road, torque, now, starting || !interpolate ? 0 : step_ms);
    }
    if (starting) {
        wheel_ffb.tick_fraction = 0;
        wheel_ffb.next_tick = now + Wheel_FFBIntervalMs(wheel_ffb.rate_hz, &wheel_ffb.tick_fraction);
        wheel_ffb.active = 1;
    }
    wheel_ffb.last_feed = now;
    if (road_clipped) {
        wheel_ffb.last_clip = now;
        wheel_ffb.clip_seen = 1;
    }
    wheel_ffb.raw = kWheelRawUnavailable;
    wheel_ffb.angle = 0.f;
    wheel_ffb.speed = 0.f;
    wheel_ffb.wall = 0.f;
    wheel_ffb.damping = 0.f;
    if (wheel_ffb.use_soft_lock || damping > 0.f || wheel_ffb.telemetry) {
        const tWheel_axis_config* axis = &config->wheel_axes[eWheel_steering];
        wheel_ffb.raw = SDL2_JoystickGetAxis(joystick, axis->axis);
        wheel_ffb.angle = Wheel_SteeringDegrees(wheel_ffb.raw, axis, config->wheel_steering_center, config->wheel_rotation_degrees);
    }
    if (wheel_ffb.use_soft_lock || damping > 0.f) {
        wheel_ffb.speed = SDL2_WheelSteeringSpeed(wheel_ffb.angle, now);
        if (wheel_ffb.use_soft_lock) {
            wheel_ffb.wall = Wheel_SoftLockForce(wheel_ffb.angle, wheel_ffb.speed, wheel_ffb.lock_degrees,
                wheel_ffb.wall_degrees, config->wheel_soft_lock_gain);
        }
        wheel_ffb.damping = Wheel_ColumnDamping(wheel_ffb.speed, damping);
    } else {
        wheel_ffb.have_steering_sample = 0;
    }
    // Stop stale motion-dependent forces immediately, not at the next interpolation tick.
    if ((wheel_ffb.wall_active && wheel_ffb.wall == 0.f)
        || (wheel_ffb.last_damping != 0.f && wheel_ffb.last_damping * wheel_ffb.damping <= 0.f)
        || (interpolate ? starting : (!wheel_ffb.playing || now - wheel_ffb.last_write >= kFFB_update_ms))) {
        SDL2_WriteWheelForce(now);
    }
    SDL2_UnlockWheelFFB();
}

static void SDL2_EndWheelAxisCapture(void) {
    for (int i = 0; i < capture_count; ++i) {
        if (capture_devices[i].joystick != NULL) {
            SDL2_JoystickClose(capture_devices[i].joystick);
        }
    }
    free(capture_devices);
    capture_devices = NULL;
    capture_count = 0;
    capture_interrupted = 0;
}

static void SDL2_CloseWheelInputs(void) {
    SDL2_CloseWheelFFB();
    for (int i = 0; i < eWheel_control_count; ++i) {
        if (wheel_inputs[i].joystick != NULL) {
            SDL2_JoystickClose(wheel_inputs[i].joystick);
        }
    }
    memset(wheel_inputs, 0, sizeof(wheel_inputs));
    for (int i = 0; i < kWheelButtonCount; ++i) {
        if (wheel_buttons[i].joystick != NULL) {
            SDL2_JoystickClose(wheel_buttons[i].joystick);
        }
    }
    memset(wheel_buttons, 0, sizeof(wheel_buttons));
}

static void SDL2_Harness_DestroyWindow(void) {
    // SDL2_GL_DeleteContext(context);
    SDL2_EndWheelAxisCapture();
    SDL2_StopWheelFFB();
    SDL2_CloseWheelInputs();
    if (wheel_ffb_timer != 0) {
        SDL2_RemoveTimer(wheel_ffb_timer);
        wheel_ffb_timer = 0;
    }
    if (wheel_output_log != NULL) {
        fclose(wheel_output_log);
        wheel_output_log = NULL;
    }
    wheel_output_log_attempted = 0;
    haptic_initialized = 0;
    joystick_initialized = 0;
    if (window != NULL) {
        SDL2_DestroyWindow(window);
    }
    SDL2_Quit(); // Joins the SDL timer thread before we destroy its mutex.
    if (wheel_ffb_mutex != NULL) {
        SDL2_DestroyMutex(wheel_ffb_mutex);
        wheel_ffb_mutex = NULL;
    }
    window = NULL;
}

static int SDL2_FindWheelDevice(const char* selector, int initial_scan) {
    int count = SDL2_NumJoysticks();
    int match = -1;
    int legacy = *selector == '\0' || strcmp(selector, "legacy:dfgt") == 0;

    if (strncmp(selector, "index:", 6) == 0) {
        char* end;
        long index = strtol(selector + 6, &end, 10);
        // Resolve the remembered instance, not whichever device happens to have this index now.
        if (!initial_scan || end == selector + 6 || *end != '\0' || index < 0 || index >= 256 || wheel_device_index_ids[index] < 0) {
            return -1;
        }
        for (int i = 0; i < count; ++i) {
            if (SDL2_JoystickGetDeviceInstanceID(i) == wheel_device_index_ids[index]) {
                return i;
            }
        }
        return -1;
    }
    for (int i = 0; i < count; ++i) {
        const char* name = SDL2_JoystickNameForIndex(i);
        if (name != NULL && (legacy ? strstr(name, "Driving Force GT") != NULL : strcmp(selector, name) == 0)) {
            if (match >= 0) {
                LOG_WARN2("Multiple devices named %s; use an index: selector to disambiguate", name);
                return -1;
            }
            match = i;
        }
    }
    return match;
}

static void SDL2_BindWheelInputs(int initial_scan) {
    for (int i = 0; i < eWheel_control_count; ++i) {
        const tWheel_axis_config* axis = &harness_game_config.wheel_axes[i];
        if (axis->axis < 0 || wheel_inputs[i].joystick != NULL) {
            continue;
        }
        const char* selector = axis->device[0] != '\0' ? axis->device : harness_game_config.wheel_axes[eWheel_steering].device;
        int index = SDL2_FindWheelDevice(selector, initial_scan);
        if (index < 0) {
            if (initial_scan) {
                LOG_WARN3("No SDL2 device for wheel input %d (%s); using keyboard", i, *selector != '\0' ? selector : "Driving Force GT");
            }
            continue;
        }
        SDL_Joystick* joystick = SDL2_JoystickOpen(index);
        if (joystick == NULL) {
            LOG_WARN2("Could not open SDL2 joystick: %s", SDL2_GetError());
        } else if (axis->axis >= SDL2_JoystickNumAxes(joystick)) {
            LOG_WARN3("SDL2 device %s has no axis %d", SDL2_JoystickNameForIndex(index), axis->axis);
            SDL2_JoystickClose(joystick);
        } else {
            wheel_inputs[i].joystick = joystick;
            LOG_INFO("Wheel input %d: %s, axis %d", i, SDL2_JoystickNameForIndex(index), axis->axis);
            if (i == eWheel_steering) {
                SDL2_LockWheelFFB();
                SDL2_OpenWheelFFBLocked(joystick, SDL2_JoystickNameForIndex(index));
                SDL2_UnlockWheelFFB();
            }
        }
    }
}

static int SDL2_HasButtonBindings(void) {
    for (int i = 0; i < kWheelButtonCount; ++i) {
        if (harness_game_config.wheel_buttons[i].index >= 0 && harness_game_config.wheel_buttons[i].device[0] != '\0') {
            return 1;
        }
    }
    return 0;
}

static void SDL2_BindWheelButtons(int initial_scan) {
    for (int i = 0; i < kWheelButtonCount; ++i) {
        const tWheel_button_binding* binding = &harness_game_config.wheel_buttons[i];
        SDL_Joystick* joystick;
        int device_index;
        int count;
        if (binding->index < 0 || binding->device[0] == '\0' || wheel_buttons[i].joystick != NULL) {
            continue;
        }
        device_index = SDL2_FindWheelDevice(binding->device, initial_scan);
        if (device_index < 0) {
            continue;
        }
        joystick = SDL2_JoystickOpen(device_index);
        if (joystick == NULL) {
            continue;
        }
        count = binding->hat_mask ? SDL2_JoystickNumHats(joystick) : SDL2_JoystickNumButtons(joystick);
        if (binding->index >= count) {
            SDL2_JoystickClose(joystick);
            continue;
        }
        wheel_buttons[i].joystick = joystick;
        LOG_INFO("Wheel button %s: %s, %s %d", gWheel_button_actions[i].ini_key, SDL2_JoystickName(joystick),
            binding->hat_mask ? "hat" : "button", binding->index);
    }
}

static void SDL2_DisarmWheelButtons(void) {
    for (int i = 0; i < kWheelButtonCount; ++i) {
        wheel_buttons[i].armed = 0;
    }
}

static tWheel_button_mask SDL2_GetWheelButtons(void) {
    tWheel_button_mask pressed = 0;
    if (!joystick_initialized || window == NULL || !(SDL2_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
        SDL2_DisarmWheelButtons();
        return 0;
    }
    for (int i = 0; i < kWheelButtonCount; ++i) {
        SDL_Joystick* joystick = wheel_buttons[i].joystick;
        const tWheel_button_binding* binding = &harness_game_config.wheel_buttons[i];
        int down;
        if (joystick == NULL || !SDL2_JoystickGetAttached(joystick)) {
            continue;
        }
        down = binding->hat_mask ? (SDL2_JoystickGetHat(joystick, binding->index) & binding->hat_mask)
                                 : SDL2_JoystickGetButton(joystick, binding->index);
        if (!down) {
            wheel_buttons[i].armed = 1;
        } else if (wheel_buttons[i].armed) {
            pressed |= (tWheel_button_mask)1 << i;
        }
    }
    return pressed;
}

static int SDL2_EnsureJoysticks(void) {
    if (!joystick_initialized) {
        joystick_initialized = SDL2_InitSubSystem(SDL_INIT_JOYSTICK) == 0;
        if (!joystick_initialized) {
            LOG_WARN2("Could not initialize SDL joystick input: %s", SDL2_GetError());
        } else {
            int count = SDL2_NumJoysticks();
            for (int i = 0; i < 256; ++i) {
                wheel_device_index_ids[i] = i < count ? SDL2_JoystickGetDeviceInstanceID(i) : -1;
            }
        }
    }
    return joystick_initialized;
}

static void SDL2_ReloadWheelInputs(void) {
    SDL2_CloseWheelInputs();
    if ((!harness_game_config.wheel_enabled && !SDL2_HasButtonBindings()) || !SDL2_EnsureJoysticks()) {
        return;
    }
    if (harness_game_config.wheel_enabled) {
        if (harness_game_config.wheel_ffb_enabled && !haptic_initialized) {
            haptic_initialized = SDL2_InitSubSystem(SDL_INIT_HAPTIC) == 0;
            if (!haptic_initialized) {
                LOG_WARN2("Could not initialize SDL2 haptics: %s", SDL2_GetError());
            }
        }
        SDL2_BindWheelInputs(1);
    }
    SDL2_BindWheelButtons(1);
}

static int SDL2_BeginWheelCapture(int digital) {
    int count;
    int have_inputs = 0;
    SDL2_StopWheelFFB();
    SDL2_EndWheelAxisCapture();
    if (window == NULL || !(SDL2_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) || !SDL2_EnsureJoysticks()) {
        return 0;
    }
    count = SDL2_NumJoysticks();
    if (count <= 0) {
        return 0;
    }
    capture_devices = calloc((size_t)count, sizeof(*capture_devices));
    if (capture_devices == NULL) {
        return 0;
    }
    capture_count = count;
    for (int i = 0; i < capture_count; ++i) {
        SDL_Joystick* joystick = SDL2_JoystickOpen(i);
        if (joystick != NULL) {
            int axes = digital ? 0 : SDL2_JoystickNumAxes(joystick);
            int buttons = digital ? SDL2_JoystickNumButtons(joystick) : 0;
            int hats = digital ? SDL2_JoystickNumHats(joystick) : 0;
            if (axes <= 0 && buttons <= 0 && hats <= 0) {
                SDL2_JoystickClose(joystick);
                continue;
            }
            capture_devices[i].joystick = joystick;
            capture_devices[i].axes = axes > 256 ? 256 : axes;
            for (int j = 0; j < capture_devices[i].axes; ++j) {
                Sint16 initial;
                capture_devices[i].rest[j] = SDL2_JoystickGetAxisInitialState(joystick, j, &initial)
                    ? SDL2_JoystickGetAxis(joystick, j) : 32768;
            }
            capture_devices[i].buttons = buttons > 256 ? 256 : buttons;
            capture_devices[i].hats = hats > 256 ? 256 : hats;
            for (int j = 0; j < capture_devices[i].buttons; ++j) {
                capture_devices[i].held_buttons[j] = SDL2_JoystickGetButton(joystick, j);
            }
            for (int j = 0; j < capture_devices[i].hats; ++j) {
                capture_devices[i].held_hats[j] = SDL2_JoystickGetHat(joystick, j);
            }
            have_inputs = 1;
        }
    }
    if (!have_inputs) {
        SDL2_EndWheelAxisCapture();
    }
    return have_inputs;
}

static int SDL2_BeginWheelAxisCapture(void) {
    return SDL2_BeginWheelCapture(0);
}

static int SDL2_BeginWheelButtonCapture(void) {
    return SDL2_BeginWheelCapture(1);
}

static int SDL2_CapturedDeviceSelector(SDL_Joystick* joystick, char* selector, size_t size) {
    int index = -1;
    int same_name = 0;
    int count = SDL2_NumJoysticks();
    SDL_JoystickID instance = SDL2_JoystickInstanceID(joystick);
    const char* name = SDL2_JoystickName(joystick);
    for (int i = 0; i < count; ++i) {
        const char* candidate = SDL2_JoystickNameForIndex(i);
        if (SDL2_JoystickGetDeviceInstanceID(i) == instance) {
            index = i;
        }
        if (name != NULL && candidate != NULL && strcmp(candidate, name) == 0) {
            same_name++;
        }
    }
    if (index < 0) {
        return 0;
    }
    // Use a name for hotplug when it is unique and can round-trip through the INI format.
    if (name != NULL && *name != '\0' && same_name == 1 && strlen(name) < 160
        && !isspace((unsigned char)name[0]) && !isspace((unsigned char)name[strlen(name) - 1])
        && strpbrk(name, ";\r\n") == NULL && strncmp(name, "index:", 6) != 0 && strcmp(name, "legacy:dfgt") != 0) {
        snprintf(selector, size, "%s", name);
    } else {
        // Do not repurpose an occupied index from the initial scan when devices have moved.
        if (index >= 256 || (wheel_device_index_ids[index] >= 0 && wheel_device_index_ids[index] != instance)) {
            return 0;
        }
        wheel_device_index_ids[index] = instance;
        snprintf(selector, size, "index:%d", index);
    }
    return 1;
}

static int SDL2_PollWheelAxisCapture(tWheel_axis_capture* capture) {
    SDL_Joystick* selected = NULL;
    int strongest = 0;
    int attached = 0;
    if (capture_interrupted || window == NULL || !(SDL2_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
        return -1;
    }
    memset(capture, 0, sizeof(*capture));
    for (int i = 0; i < capture_count; ++i) {
        SDL_Joystick* joystick = capture_devices[i].joystick;
        if (joystick == NULL || !SDL2_JoystickGetAttached(joystick)) {
            continue;
        }
        attached = 1;
        for (int j = 0; j < capture_devices[i].axes; ++j) {
            int* rest = &capture_devices[i].rest[j];
            Sint16 initial;
            int raw;
            int movement;
            if (!SDL2_JoystickGetAxisInitialState(joystick, j, &initial)) {
                continue;
            }
            raw = SDL2_JoystickGetAxis(joystick, j);
            if (*rest == 32768) {
                *rest = initial;
            }
            movement = Wheel_CaptureMovement(*rest, raw);
            if (movement > strongest) {
                strongest = movement;
                capture->axis = j;
                capture->rest = *rest;
                capture->moved = raw;
                selected = joystick;
            }
        }
    }
    if (selected != NULL) {
        return SDL2_CapturedDeviceSelector(selected, capture->device, sizeof(capture->device)) ? 1 : -2;
    }
    return attached ? 0 : -1;
}

static int SDL2_CaptureButton(SDL_Joystick* joystick, int index, int mask, tWheel_button_binding* capture) {
    memset(capture, 0, sizeof(*capture));
    capture->index = index;
    capture->hat_mask = mask;
    return SDL2_CapturedDeviceSelector(joystick, capture->device, sizeof(capture->device)) ? 1 : -2;
}

static int SDL2_PollWheelButtonCapture(tWheel_button_binding* capture) {
    int attached = 0;
    if (capture_interrupted || window == NULL || !(SDL2_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
        return -1;
    }
    for (int i = 0; i < capture_count; ++i) {
        SDL_Joystick* joystick = capture_devices[i].joystick;
        if (joystick == NULL || !SDL2_JoystickGetAttached(joystick)) {
            continue;
        }
        attached = 1;
        for (int j = 0; j < capture_devices[i].buttons; ++j) {
            Uint8 value = SDL2_JoystickGetButton(joystick, j);
            if (value && !capture_devices[i].held_buttons[j]) {
                return SDL2_CaptureButton(joystick, j, 0, capture);
            }
            capture_devices[i].held_buttons[j] &= value;
        }
        for (int j = 0; j < capture_devices[i].hats; ++j) {
            Uint8 value = SDL2_JoystickGetHat(joystick, j);
            Uint8 direction = value & ~capture_devices[i].held_hats[j];
            if (direction != 0 && (direction & (direction - 1)) == 0) {
                return SDL2_CaptureButton(joystick, j, direction, capture);
            }
            capture_devices[i].held_hats[j] &= value;
        }
    }
    return attached ? 0 : -1;
}

static void SDL2_DisarmPedals(void) {
    for (int i = eWheel_throttle; i < eWheel_control_count; ++i) {
        wheel_inputs[i].pedal_armed = 0;
    }
}

static unsigned int SDL2_Harness_GetWheelAxes(int values[eWheel_control_count], int* raw_steering) {
    const tHarness_game_config* config = &harness_game_config;
    unsigned int available = 0;

    if (!joystick_initialized || window == NULL) {
        return 0;
    }
    if (!(SDL2_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
        SDL2_DisarmPedals();
        return 0;
    }
    for (int i = 0; i < eWheel_control_count; ++i) {
        const tWheel_axis_config* axis = &config->wheel_axes[i];
        SDL_Joystick* joystick = wheel_inputs[i].joystick;
        Sint16 initial;
        if (joystick == NULL || !SDL2_JoystickGetAttached(joystick) || !SDL2_JoystickGetAxisInitialState(joystick, axis->axis, &initial)) {
            continue;
        }
        int raw = SDL2_JoystickGetAxis(joystick, axis->axis);
        if (i == eWheel_steering) {
            if (raw_steering != NULL) {
                *raw_steering = raw;
            }
            values[i] = Wheel_MapSteering(raw, axis, config->wheel_steering_center, config->wheel_rotation_degrees, config->wheel_lock_degrees);
        } else {
            values[i] = Wheel_MapPedal(raw, axis);
            // Require a released sample before accepting pedal travel.
            if (values[i] < 0) {
                wheel_inputs[i].pedal_armed = 1;
            }
            if (!wheel_inputs[i].pedal_armed) {
                continue;
            }
        }
        available |= 1u << i;
    }
    return available;
}

// Checks whether the `flag_check` is the only modifier applied.
// e.g. is_only_modifier(event.key.keysym.mod, KMOD_ALT) returns true when only the ALT key was pressed
static int is_only_key_modifier(int modifier_flags, int flag_check) {
    return (modifier_flags & flag_check) && (modifier_flags & (KMOD_CTRL | KMOD_SHIFT | KMOD_ALT | KMOD_GUI)) == (modifier_flags & flag_check);
}

static void SDL2_Harness_ProcessWindowMessages(void) {
    SDL_Event event;

    while (SDL2_PollEvent(&event)) {
        switch (event.type) {
        case SDL_JOYDEVICEADDED:
            if (joystick_initialized) {
                if (harness_game_config.wheel_enabled) {
                    SDL2_BindWheelInputs(0);
                }
                SDL2_BindWheelButtons(0);
            }
            break;
        case SDL_JOYDEVICEREMOVED:
            for (int i = 0; i < eWheel_control_count; ++i) {
                SDL_Joystick* joystick = wheel_inputs[i].joystick;
                if (joystick != NULL && event.jdevice.which == SDL2_JoystickInstanceID(joystick)) {
                    if (i == eWheel_steering) {
                        SDL2_CloseWheelFFB();
                    }
                    SDL2_JoystickClose(joystick);
                    wheel_inputs[i].joystick = NULL;
                    wheel_inputs[i].pedal_armed = 0;
                }
            }
            for (int i = 0; i < kWheelButtonCount; ++i) {
                SDL_Joystick* joystick = wheel_buttons[i].joystick;
                if (joystick != NULL && event.jdevice.which == SDL2_JoystickInstanceID(joystick)) {
                    SDL2_JoystickClose(joystick);
                    wheel_buttons[i].joystick = NULL;
                    wheel_buttons[i].armed = 0;
                }
            }
            if (joystick_initialized) {
                if (harness_game_config.wheel_enabled) {
                    SDL2_BindWheelInputs(0);
                }
                SDL2_BindWheelButtons(0);
            }
            break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            if (event.key.windowID != SDL2_GetWindowID(window)) {
                continue;
            }
            if (event.key.keysym.sym == SDLK_RETURN) {
                if (event.key.type == SDL_KEYDOWN) {
                    if ((event.key.keysym.mod & (KMOD_CTRL | KMOD_SHIFT | KMOD_ALT | KMOD_GUI))) {
                        // Ignore keydown of RETURN when used together with some modifier
                        return;
                    }
                } else if (event.key.type == SDL_KEYUP) {
                    if (is_only_key_modifier(event.key.keysym.mod, KMOD_ALT)) {
                        SDL2_SetWindowFullscreen(window, (SDL2_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                    }
                }
            }

            // Map incoming SDL scancode to PC scan code as used by game code
            int dethrace_scancode = sdl_scancode_map[event.key.keysym.scancode];
            if (dethrace_scancode == 0) {
                LOG_WARN3("unexpected scan code %s (%d)", SDL2_GetScancodeName(event.key.keysym.scancode), event.key.keysym.scancode);
                return;
            }

            if (event.type == SDL_KEYDOWN) {
                key_state[dethrace_scancode >> 5] |= (1 << (dethrace_scancode & 0x1F));
            } else {
                key_state[dethrace_scancode >> 5] &= ~(1 << (dethrace_scancode & 0x1F));
            }
            gKeyHandler_func();
            break;

        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_RESIZED) {
                calculate_viewport(event.window.data1, event.window.data2);
            } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                SDL2_DisarmPedals();
                SDL2_DisarmWheelButtons();
                SDL2_StopWheelFFB();
                capture_interrupted = 1;
            }
            break;

        case SDL_QUIT:
            SDL2_StopWheelFFB();
            QuitGame();
        }
    }
}

static void SDL2_Harness_SetKeyHandler(void (*handler_func)(void)) {
    gKeyHandler_func = handler_func;
}

static void SDL2_Harness_GetKeyboardState(br_uint_32* buffer) {
    memcpy(buffer, key_state, sizeof(key_state));
}

static int SDL2_Harness_GetMouseButtons(int* pButton1, int* pButton2) {
    if (SDL2_GetMouseFocus() != window) {
        *pButton1 = 0;
        *pButton2 = 0;
        return 0;
    }
    int state = SDL2_GetMouseState(NULL, NULL);
    *pButton1 = state & SDL_BUTTON_LMASK;
    *pButton2 = state & SDL_BUTTON_RMASK;
    return 0;
}

static int SDL2_Harness_GetMousePosition(int* pX, int* pY) {
    int window_width, window_height;
    float lX, lY;

    if (SDL2_GetMouseFocus() != window) {
        return 0;
    }
    SDL2_GetWindowSize(window, &window_width, &window_height);

    SDL2_GetMouseState(pX, pY);
    if (renderer != NULL) {
        // software renderer
        SDL2_RenderWindowToLogical(renderer, *pX, *pY, &lX, &lY);
    } else {
        // hardware renderer
        // handle case where window is stretched larger than the pixel size
        lX = *pX * (640.0f / window_width);
        lY = *pY * (480.0f / window_height);
    }
    *pX = (int)lX;
    *pY = (int)lY;
    return 0;
}

static void limit_fps(void) {
    Uint32 now = SDL2_GetTicks();
    if (last_frame_time != 0) {
        unsigned int frame_time = now - last_frame_time;
        last_frame_time = now;
        if (frame_time < 100) {
            int sleep_time = (1000 / harness_game_config.fps) - frame_time;
            if (sleep_time > 5) {
                gHarness_platform.Sleep(sleep_time);
            }
        }
    }
    last_frame_time = SDL2_GetTicks();
}

static int SDL2_Harness_ShowErrorMessage(char* title, char* message) {
    fprintf(stderr, "%s", message);
    SDL2_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, message, window);
    return 0;
}

static void SDL2_Harness_CreateWindow(const char* title, int width, int height, tHarness_window_type window_type) {
    int window_width, window_height;
    Uint32 extra_window_flags;

    render_width = width;
    render_height = height;

    window_width = width;
    window_height = height;

    // special case lores and make a bigger window
    if (width == 320 && height == 200) {
        window_width = 640;
        window_height = 480;
    }

    if (SDL2_Init(SDL_INIT_VIDEO) != 0) {
        LOG_PANIC2("SDL_INIT_VIDEO error: %s", SDL2_GetError());
    }
    wheel_ffb_mutex = SDL2_CreateMutex();

    extra_window_flags = SDL_WINDOW_RESIZABLE;
    if (harness_game_config.start_full_screen) {
        extra_window_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }

    if (window_type == eWindow_type_opengl) {

        window = SDL2_CreateWindow(title,
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            window_width, window_height,
            extra_window_flags | SDL_WINDOW_OPENGL);

        if (window == NULL) {
            LOG_PANIC2("Failed to create window: %s", SDL2_GetError());
        }

        SDL2_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL2_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL2_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        gl_context = SDL2_GL_CreateContext(window);

        if (gl_context == NULL) {
            LOG_WARN2("Failed to create OpenGL core profile: %s. Trying OpenGLES...", SDL2_GetError());
            SDL2_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
            SDL2_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
            SDL2_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
            gl_context = SDL2_GL_CreateContext(window);
        }
        if (gl_context == NULL) {
            LOG_PANIC2("Failed to create OpenGL context: %s", SDL2_GetError());
        }
        SDL2_GL_SetSwapInterval(1);

    } else {
        window = SDL2_CreateWindow(title,
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            window_width, window_height,
            extra_window_flags);
        if (window == NULL) {
            LOG_PANIC2("Failed to create window: %s", SDL2_GetError());
        }

        renderer = SDL2_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);
        if (renderer == NULL) {
            LOG_PANIC2("Failed to create renderer: %s", SDL2_GetError());
        }
        SDL2_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL2_RenderSetLogicalSize(renderer, render_width, render_height);

        screen_texture = SDL2_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        if (screen_texture == NULL) {
            SDL_RendererInfo info;
            SDL2_GetRendererInfo(renderer, &info);
            for (Uint32 i = 0; i < info.num_texture_formats; i++) {
                LOG_INFO2("%s\n", SDL2_GetPixelFormatName(info.texture_formats[i]));
            }
            LOG_PANIC2("Failed to create screen_texture: %s", SDL2_GetError());
        }
    }

    // Open devices after creating the window so haptic drivers can use it.
    SDL2_ReloadWheelInputs();
    SDL2_ShowCursor(SDL_DISABLE);

    viewport.x = 0;
    viewport.y = 0;
    viewport.scale_x = 1;
    viewport.scale_y = 1;
}

static void SDL2_Harness_Swap(br_pixelmap* back_buffer) {
    int i;
    int dest_pitch;
    uint8_t* src_pixels;
    br_uint_32* dest_pixels;

    SDL2_Harness_ProcessWindowMessages();

    if (gl_context != NULL) {
        SDL2_GL_SwapWindow(window);
    } else {
        src_pixels = back_buffer->pixels;

        SDL2_LockTexture(screen_texture, NULL, (void**)&dest_pixels, &dest_pitch);
        for (i = 0; i < back_buffer->height * back_buffer->width; i++) {
            *dest_pixels = converted_palette[*src_pixels];
            dest_pixels++;
            src_pixels++;
        }
        SDL2_UnlockTexture(screen_texture);
        SDL2_RenderClear(renderer);
        SDL2_RenderCopy(renderer, screen_texture, NULL, NULL);
        SDL2_RenderPresent(renderer);
        last_screen_src = back_buffer;
    }

    if (harness_game_config.fps != 0) {
        limit_fps();
    }
}

static void SDL2_Harness_PaletteChanged(br_colour entries[256]) {
    int i;
    for (i = 0; i < 256; i++) {
        converted_palette[i] = (0xffu << 24 | BR_RED(entries[i]) << 16 | BR_GRN(entries[i]) << 8 | BR_BLU(entries[i]));
    }
    if (last_screen_src != NULL) {
        SDL2_Harness_Swap(last_screen_src);
    }
}

static void SDL2_Harness_GetViewport(int* x, int* y, float* width_multipler, float* height_multiplier) {
    *x = viewport.x;
    *y = viewport.y;
    *width_multipler = viewport.scale_x;
    *height_multiplier = viewport.scale_y;
}

static int SDL2_Harness_Platform_Init(tHarness_platform* platform) {
    if (SDL2_LoadSymbols() != 0) {
        return 1;
    }
    platform->ProcessWindowMessages = SDL2_Harness_ProcessWindowMessages;
    platform->Sleep = SDL2_Delay;
    platform->GetTicks = SDL2_GetTicks;
    platform->ShowCursor = SDL2_ShowCursor;
    platform->SetWindowPos = SDL2_Harness_SetWindowPos;
    platform->DestroyWindow = SDL2_Harness_DestroyWindow;
    platform->SetKeyHandler = SDL2_Harness_SetKeyHandler;
    platform->GetKeyboardState = SDL2_Harness_GetKeyboardState;
    platform->GetWheelAxes = SDL2_Harness_GetWheelAxes;
    platform->BeginWheelAxisCapture = SDL2_BeginWheelAxisCapture;
    platform->PollWheelAxisCapture = SDL2_PollWheelAxisCapture;
    platform->BeginWheelButtonCapture = SDL2_BeginWheelButtonCapture;
    platform->PollWheelButtonCapture = SDL2_PollWheelButtonCapture;
    platform->EndWheelCapture = SDL2_EndWheelAxisCapture;
    platform->GetWheelButtons = SDL2_GetWheelButtons;
    platform->DisarmWheelButtons = SDL2_DisarmWheelButtons;
    platform->ReloadWheelInputs = SDL2_ReloadWheelInputs;
    platform->SetWheelTorque = SDL2_Harness_SetWheelTorque;
    platform->GetWheelFFBStatus = SDL2_GetWheelFFBStatus;
    platform->GetMousePosition = SDL2_Harness_GetMousePosition;
    platform->GetMouseButtons = SDL2_Harness_GetMouseButtons;
    platform->ShowErrorMessage = SDL2_Harness_ShowErrorMessage;

    platform->CreateWindow_ = SDL2_Harness_CreateWindow;
    platform->Swap = SDL2_Harness_Swap;
    platform->PaletteChanged = SDL2_Harness_PaletteChanged;
    platform->GL_GetProcAddress = SDL2_GL_GetProcAddress;
    platform->GetViewport = SDL2_Harness_GetViewport;
    return 0;
};

const tPlatform_bootstrap SDL2_bootstrap = {
    "sdl2",
    "SDL2 video backend (libsdl.org)",
    ePlatform_cap_software | ePlatform_cap_opengl,
    SDL2_Harness_Platform_Init,
};
