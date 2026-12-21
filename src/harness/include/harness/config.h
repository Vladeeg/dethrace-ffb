#ifndef HARNESS_CONFIG_H
#define HARNESS_CONFIG_H

#include "harness/transmission.h"
#include "harness/wheel.h"
#include <stddef.h>

#define MAX_PATH 1024

typedef enum tHarness_game_type {
    eGame_none,
    eGame_carmageddon,
    eGame_splatpack,
    eGame_carmageddon_demo,
    eGame_splatpack_demo,
    eGame_splatpack_xmas_demo,
} tHarness_game_type;

typedef enum {
    eGameLocalization_none,
    eGameLocalization_german,
    eGameLocalization_polish,
    eGameLocalization_french,
} tHarness_game_localization;

typedef struct tHarness_game_info {
    tHarness_game_type mode;
    tHarness_game_localization localization;
    struct {
        // different between carmageddon and splatpack
        char* INTRO_SMK_FILE;
        // different between demo and full game
        char* GERMAN_LOADSCRN;
        // some versions have an ascii table built-in, others provide it through KEYBOARD.COK
        int requires_ascii_table;
        // built-in keyboard look-up table for certain localized Carmageddon releases
        int* ascii_table;
        // built-in shifted keyboard look-up table for certain localized Carmageddon releases
        int* ascii_shift_table;
    } defines;
    int data_dir_has_3dfx_assets;
} tHarness_game_info;

typedef struct tHarness_game_dir {
    char name[256];
    char directory[MAX_PATH];
} tHarness_game_dir;

typedef struct tHarness_game_config {
    int enable_cd_check;
    int physics_per_frame;
    int traction_control;
    tTransmission_mode transmission_mode;
    float fps;
    int freeze_timer;
    unsigned demo_timeout;
    int enable_diagnostics;
    float volume_multiplier;
    int start_full_screen;
    int gore_check;
    int sound_options;

    int wheel_enabled;
    tWheel_axis_config wheel_axes[eWheel_control_count];
    tWheel_button_binding wheel_buttons[kWheelButtonCount];
    int wheel_steering_center;
    int wheel_rotation_degrees;
    int wheel_lock_degrees;
    int wheel_ffb_enabled;
    int wheel_ffb_gain;
    int wheel_ffb_interpolation_hz;
    int wheel_ffb_meter;
    int wheel_ffb_invert;
    int wheel_ffb_telemetry;
    int wheel_soft_lock;
    int wheel_soft_lock_gain;
    int wheel_soft_lock_wall_degrees;

    int verbose;
    int opengl_3dfx_mode;
    int game_completed;

    int install_signalhandler;
    int no_bind;
    char network_adapter_name[256];
    char platform_name[256];

    char selected_dir[MAX_PATH];
    int game_dirs_count;
    tHarness_game_dir game_dirs[10];
    char default_game[256];
} tHarness_game_config;

enum { kWheelSettingsCount = 10, kWheelFFBMaxGainPercent = 200 };

typedef struct tWheel_setting {
    const char* label;
    const char* ini_key;
    int min;
    int max;
    int step;
    size_t offset;
} tWheel_setting;

extern const tWheel_setting gWheel_settings[kWheelSettingsCount];
void Harness_GetWheelSettings(int values[kWheelSettingsCount]);
int Harness_SaveCarSettings(int traction_control, tTransmission_mode transmission_mode);
void Harness_GetWheelBindings(tWheel_bindings* bindings);

typedef struct tWheel_button_action {
    const char* label;
    const char* ini_key;
    int keymap;
} tWheel_button_action;
extern const tWheel_button_action gWheel_button_actions[kWheelButtonCount];
int Harness_SaveWheelSettings(const int values[kWheelSettingsCount], const tWheel_bindings* bindings,
    const tWheel_button_binding buttons[kWheelButtonCount]);

extern tHarness_game_info harness_game_info;
extern tHarness_game_config harness_game_config;

#endif
