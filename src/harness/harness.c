#include "harness.h"
#include "../DETHRACE/constants.h"
#include "ascii_tables.h"
#include "include/harness/config.h"
#include "include/harness/hooks.h"
#include "include/harness/os.h"
#include "ini.h"
#include "version.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

extern br_uint_32 gI_am_cheating;
extern int gSound_override;
extern int gSausage_override;
extern int gGraf_spec_index;

extern void Harness_Platform_Init(tHarness_platform* platform);

extern const tPlatform_bootstrap SDL1_bootstrap;
extern const tPlatform_bootstrap SDL2_bootstrap;
extern const tPlatform_bootstrap SDL3_bootstrap;

static const tPlatform_bootstrap* platform_bootstraps[] = {
#if defined(DETHRACE_PLATFORM_SDL3)
    &SDL3_bootstrap,
#define HAS_PLATFORM_BOOTSTRAP
#endif
#if defined(DETHRACE_PLATFORM_SDL2)
    &SDL2_bootstrap,
#define HAS_PLATFORM_BOOTSTRAP
#endif
#if defined(DETHRACE_PLATFORM_SDL1)
    &SDL1_bootstrap,
#define HAS_PLATFORM_BOOTSTRAP
#endif
#ifndef HAS_PLATFORM_BOOTSTRAP
    // This is the case for MSVC 4.20 builds
    NULL
#endif
};

#define safe_strcpy(DEST, SRC)                \
    do {                                      \
        strncpy((DEST), (SRC), sizeof(DEST)); \
        (DEST)[sizeof(DEST) - 1] = '\0';      \
    } while (0)

// SplatPack or Carmageddon. This is where we represent the code differences between the two. For example, the intro smack file.
tHarness_game_info harness_game_info;

// Configuration options
tHarness_game_config harness_game_config;

// Platform hooks
tHarness_platform gHarness_platform;

static int Harness_ProcessCommandLine(int* argc, char* argv[]);
static int Harness_ProcessIniFile(void);
static void LoadWheelMenuSettings(void);
static void LoadCarSettings(void);
static void ValidateWheelAxes(void);

static struct {
    int gain;
    int legacy_drive;
    int legacy_output;
} wheel_ini_ffb;

static const char* const wheel_control_names[eWheel_control_count] = { "Steering", "Throttle", "Brake", "Handbrake", "Clutch" };

const tWheel_button_action gWheel_button_actions[kWheelButtonCount] = {
    { "Accelerate", "Accelerate", 48 },
    { "Brake / reverse", "BrakeReverse", 49 },
    { "Turn left", "TurnLeft", 46 },
    { "Turn right", "TurnRight", 47 },
    { "Handbrake", "Handbrake", 53 },
    { "Wheelspin / downshift", "Wheelspin", 55 },
    { "Gear up", "GearUp", KEYMAP_GEAR_UP },
    { "Gear down", "GearDown", KEYMAP_GEAR_DOWN },
    { "Horn", "Horn", 58 },
    { "Repair", "Repair", KEYMAP_REPAIR },
    { "Recover", "Recover", KEYMAP_RECOVERY },
    { "Pause / back", "Pause", KEYMAP_ESCAPE },
    { "Action replay", "Replay", KEYMAP_REPLAYMODE },
    { "Cockpit view", "Cockpit", KEYMAP_COCKPIT },
    { "Look left", "LookLeft", KEYMAP_LOOK_LEFT },
    { "Look forward", "LookForward", KEYMAP_LOOK_FORWARD },
    { "Look right", "LookRight", KEYMAP_LOOK_RIGHT },
    { "Mirror", "Mirror", KEYMAP_MIRROR },
    { "Pratcam", "Pratcam", KEYMAP_PRATCAM },
    { "Map", "Map", KEYMAP_MAP },
    { "Buy armour", "BuyArmour", KEYMAP_BUY_ARMOUR },
    { "Buy power", "BuyPower", KEYMAP_BUY_POWER },
    { "Buy offence", "BuyOffence", KEYMAP_BUY_OFFENSE },
    { "View network player", "ViewNetPlayer", KEYMAP_VIEW_NETPLAYER },
    { "Network chat", "Chat", KEYMAP_SEND_MESSAGE },
    { "Sound", "Sound", KEYMAP_SOUND },
    { "Pedestrian mode", "Pedestrians", KEYMAP_PEDESTRIANS },
    { "Info", "Info", KEYMAP_INFO },
    { "Checkpoint arrow", "Arrow", KEYMAP_ARROW },
    { "Smaller screen", "ScreenSmaller", KEYMAP_SCREEN_SMALLER },
    { "Larger screen", "ScreenLarger", KEYMAP_SCREEN_LARGER },
    { "Save game", "SaveGame", KEYMAP_SAVE },
    { "Load game", "LoadGame", KEYMAP_LOAD },
};
static unsigned int wheel_binding_overrides;
static int wheel_enabled_in_ini;

static int Harness_InitPlatform(void) {
    int required_caps = 0;

    const tPlatform_bootstrap* selected_bootstrap = NULL;

    if (harness_game_config.opengl_3dfx_mode) {
        required_caps &= ~ePlatform_cap_video_mask;
        required_caps |= ePlatform_cap_opengl;
    }

    if (strlen(harness_game_config.platform_name) != 0) {
        size_t i;
        for (i = 0; i < BR_ASIZE(platform_bootstraps); i++) {
            if (strcasecmp(platform_bootstraps[i]->name, harness_game_config.platform_name) == 0) {
                if ((platform_bootstraps[i]->capabilities & required_caps) != required_caps) {
                    fprintf(stderr, "Platform \"%s\" does not support required capabilities. Try another video driver and/or add/remove --opengl\n", platform_bootstraps[i]->name);
                    return 1;
                }
                selected_bootstrap = platform_bootstraps[i];
                break;
            }
        }
        if (selected_bootstrap == NULL) {
            fprintf(stderr, "Could not find a platform named \"%s\"\n", harness_game_config.platform_name);
            return 1;
        }
        if (selected_bootstrap->init(&gHarness_platform) != 0) {
            fprintf(stderr, "%s initialization failed\n", selected_bootstrap->name);
            return 1;
        }
    } else {
        size_t i;
        for (i = 0; i < BR_ASIZE(platform_bootstraps); i++) {
            LOG_DEBUG2("Attempting video driver \"%s\"", platform_bootstraps[i]->name);
            if ((platform_bootstraps[i]->capabilities & required_caps) != required_caps) {
                fprintf(stderr, "Skipping platform \"%s\". Does not support required capabilities.\n", platform_bootstraps[i]->name);
                continue;
            }
            LOG_DEBUG2("Try platform \"%s\"...", platform_bootstraps[i]->name);
            if (platform_bootstraps[i]->init(&gHarness_platform) == 0) {
                selected_bootstrap = platform_bootstraps[i];
                break;
            }
        }
        if (selected_bootstrap == NULL) {
            fprintf(stderr, "Could not find a supported platform\n");
            return 1;
        }
    }
    LOG_INFO3("Platform: %s (%s)", selected_bootstrap->name, selected_bootstrap->description);

    return 0;
}

static void Harness_DetectGameMode(void) {
    FILE* f;
    int filesize;
    char* buffer;
    int nb;

    if (access("DATA/RACES/CASTLE.TXT", F_OK) != -1) {
        // All splatpack edition have the castle track
        if (access("DATA/RACES/CASTLE2.TXT", F_OK) != -1) {
            // Only the full splat release has the castle2 track
            harness_game_info.defines.INTRO_SMK_FILE = "MIX_INTR.SMK";
            harness_game_info.defines.GERMAN_LOADSCRN = "LOADSCRN.PIX";
            harness_game_info.mode = eGame_splatpack;
            printf("Game mode: Splat Pack\n");
        } else if (access("DATA/RACES/TINSEL.TXT", F_OK) != -1) {
            // Only the the splat x-mas demo has the tinsel track
            harness_game_info.defines.INTRO_SMK_FILE = "MIX_INTR.SMK";
            harness_game_info.defines.GERMAN_LOADSCRN = "";
            harness_game_info.mode = eGame_splatpack_xmas_demo;
            printf("Game mode: Splat Pack X-mas demo\n");
        } else {
            // Assume we're using the splatpack demo
            harness_game_info.defines.INTRO_SMK_FILE = "MIX_INTR.SMK";
            harness_game_info.defines.GERMAN_LOADSCRN = "";
            harness_game_info.mode = eGame_splatpack_demo;
            printf("Game mode: Splat Pack demo\n");
        }
    } else if (access("DATA/RACES/CITYB3.TXT", F_OK) != -1) {
        // All non-splatpack edition have the cityb3 track
        if (access("DATA/RACES/CITYA1.TXT", F_OK) == -1) {
            // The demo does not have the citya1 track
            harness_game_info.defines.INTRO_SMK_FILE = "";
            harness_game_info.defines.GERMAN_LOADSCRN = "COWLESS.PIX";
            harness_game_info.mode = eGame_carmageddon_demo;
            printf("Game mode: Carmageddon demo\n");
        } else {
            goto carmageddon;
        }
    } else {
    carmageddon:
        if (access("DATA/CUTSCENE/Mix_intr.smk", F_OK) == -1) {
            harness_game_info.defines.INTRO_SMK_FILE = "Mix_intr.smk";
        } else {
            harness_game_info.defines.INTRO_SMK_FILE = "MIX_INTR.SMK";
        }
        harness_game_info.defines.GERMAN_LOADSCRN = "LOADSCRN.PIX";
        harness_game_info.mode = eGame_carmageddon;
        printf("Game mode: Carmageddon\n");
    }

    harness_game_info.localization = eGameLocalization_none;
    if (access("DATA/TRNSLATE.TXT", F_OK) != -1) {
        f = fopen("DATA/TRNSLATE.TXT", "rb");
        fseek(f, 0, SEEK_END);
        filesize = ftell(f);
        fseek(f, 0, SEEK_SET);
        buffer = malloc(filesize + 1);
        nb = fread(buffer, 1, filesize, f);
        if (nb != filesize) {
            LOG_PANIC("Unable to read DATA/TRNSLATE.TXT");
        }
        buffer[filesize] = '\0';
        fclose(f);
        if (strstr(buffer, "NEUES SPIEL") != NULL) {
            harness_game_info.localization = eGameLocalization_german;
            LOG_INFO2("Language: \"%s\"", "German");
        } else if (strstr(buffer, "NOWA GRA") != NULL) {
            harness_game_info.localization = eGameLocalization_polish;
            LOG_INFO2("Language: \"%s\"", "Polish");
        } else if (strstr(buffer, "NOUVELLE PARTIE") != NULL) {
            harness_game_info.localization = eGameLocalization_french;
            LOG_INFO2("Language: \"%s\"", "French");
        } else {
            LOG_INFO("Language: unrecognized");
        }
        free(buffer);
    }

    switch (harness_game_info.mode) {
    case eGame_carmageddon:
        switch (harness_game_info.localization) {
        case eGameLocalization_german:
            harness_game_info.defines.requires_ascii_table = 1;
            harness_game_info.defines.ascii_table = carmageddon_german_ascii_tables.ascii;
            harness_game_info.defines.ascii_shift_table = carmageddon_german_ascii_tables.ascii_shift;
            break;
        default:
            harness_game_info.defines.ascii_table = carmageddon_ascii_tables.ascii;
            harness_game_info.defines.ascii_shift_table = carmageddon_ascii_tables.ascii_shift;
            break;
        }
        break;
    case eGame_carmageddon_demo:
        harness_game_info.defines.ascii_table = demo_ascii_tables.ascii;
        harness_game_info.defines.ascii_shift_table = demo_ascii_tables.ascii_shift;
        break;
    case eGame_splatpack_demo:
    case eGame_splatpack_xmas_demo:
        harness_game_info.defines.ascii_table = xmas_ascii_tables.ascii;
        harness_game_info.defines.ascii_shift_table = xmas_ascii_tables.ascii_shift;
        break;
    default:
        break;
    }

    // 3dfx code paths require at least smoke.pix which is used instead of writing smoke directly to framebuffer
    if (access("DATA/PIXELMAP/SMOKE.PIX", F_OK) != -1) {
        harness_game_info.data_dir_has_3dfx_assets = 1;
    }
}

void Harness_DetectAndSetWorkingDirectory(char* argv0) {
    char* path;
    char* env_var;
    char pref_path[MAX_PATH];

    env_var = getenv("DETHRACE_ROOT_DIR");

    if (strlen(harness_game_config.selected_dir) > 0) {
        path = harness_game_config.selected_dir;
    } else if (env_var != NULL) {
        LOG_INFO2("DETHRACE_ROOT_DIR is set to '%s'", env_var);
        path = env_var;
    } else {
        path = OS_GetWorkingDirectory(argv0);
        if (access("DATA/GENERAL.TXT", F_OK) == 0) {
            // good, found
        } else if (OS_GetPrefPath(pref_path, "dethrace") == 0) {
            path = pref_path;
        } else {
            // no pref path (e.g. HOME without .local): stay in the current directory
            path = NULL;
        }
    }

    // if root_dir is null or empty, no need to chdir
    if (path != NULL && path[0] != '\0') {
        printf("Using game directory: %s\n", path);
        if (chdir(path) != 0) {
            LOG_PANIC2("Failed to chdir. Error is %s", strerror(errno));
        }
    }
}

int Harness_Init(int* argc, char* argv[]) {
    int axis;

    printf("Dethrace version: %s\n", DETHRACE_VERSION);

    memset(&harness_game_info, 0, sizeof(harness_game_info));

    // disable the original CD check code
    harness_game_config.enable_cd_check = 0;
    // original physics updates every 40ms, causing noticable camera juddering when cornering at slow speed
    // this setting runs physics every frame, smoothing movement out.
    // disabled by default for now until we are happy it doesn't cause other issues
    harness_game_config.physics_per_frame = 0;
    harness_game_config.traction_control = 1;
    harness_game_config.transmission_mode = eTransmission_arcade;
    // limit to 60 fps by default
    harness_game_config.fps = 60;
    // do not freeze timer
    harness_game_config.freeze_timer = 0;
    // default demo time out is 240s
    harness_game_config.demo_timeout = 240000;
    // disable developer diagnostics by default
    harness_game_config.enable_diagnostics = 0;
    // no volume multiplier
    harness_game_config.volume_multiplier = 1.0f;
    // start window in windowed mode
    harness_game_config.start_full_screen = 1;
    // Disable gore check emulation
    harness_game_config.gore_check = 0;
    // Disable "Sound Options" menu
    harness_game_config.sound_options = 0;
    harness_game_config.wheel_rotation_degrees = 900;
    harness_game_config.wheel_lock_degrees = 540;
    wheel_ini_ffb.gain = -1;
    wheel_ini_ffb.legacy_drive = 100;
    wheel_ini_ffb.legacy_output = 10;
    harness_game_config.wheel_ffb_interpolation_hz = kWheelFFBBaseHz;
    harness_game_config.wheel_ffb_meter = 1;
    harness_game_config.wheel_soft_lock_gain = 12;
    harness_game_config.wheel_soft_lock_wall_degrees = 25;
    for (axis = 0; axis < eWheel_control_count; ++axis) {
        harness_game_config.wheel_axes[axis].axis = -1;
        harness_game_config.wheel_axes[axis].min = -32768;
        harness_game_config.wheel_axes[axis].max = 32767;
    }
    for (axis = 0; axis < kWheelButtonCount; ++axis) {
        harness_game_config.wheel_buttons[axis].index = -1;
    }
    // Skip binding socket to allow local network testing
    harness_game_config.no_bind = 0;
    // Disable verbose logging
    harness_game_config.verbose = 0;

    // install signal handler
    harness_game_config.install_signalhandler = 1;

    // first load ini file if exists
    Harness_ProcessIniFile();
    LoadCarSettings();
    wheel_enabled_in_ini = harness_game_config.wheel_enabled;
    LoadWheelMenuSettings();
    // Preserve the old effective linear gain without retaining a separate output cap.
    harness_game_config.wheel_ffb_gain = wheel_ini_ffb.gain >= 0 ? wheel_ini_ffb.gain
        : (wheel_ini_ffb.legacy_drive * wheel_ini_ffb.legacy_output + 50) / 100;
    ValidateWheelAxes();
    if (!harness_game_config.traction_control) {
        LOG_INFO("Traction control disabled for the player's car in single-player");
    }

    // then override any config options with command line args
    if (Harness_ProcessCommandLine(argc, argv) != 0) {
        fprintf(stderr, "Failed to parse harness command line\n");
        return 1;
    }

    // now resolve the platform
    if (Harness_InitPlatform() != 0) {
        return 1;
    }

    if (harness_game_config.install_signalhandler) {
        OS_InstallSignalHandler(argv[0]);
    }

    Harness_DetectAndSetWorkingDirectory(argv[0]);

    if (harness_game_info.mode == eGame_none) {
        Harness_DetectGameMode();
    }

    if (harness_game_config.opengl_3dfx_mode && !harness_game_info.data_dir_has_3dfx_assets) {
        printf("Error: data directory does not contain 3dfx assets so opengl mode cannot be used\n");
        exit(1);
    }

    return 0;
}

void Harness_Quit(void) {

    if (harness_game_config.install_signalhandler) {
        OS_RemoveSignalHandler();
    }
}

int Harness_ProcessCommandLine(int* argc, char* argv[]) {
    int i, j;
    char* val;
    for (i = 1; i < *argc;) {
        int consumed = -1;

        if (strcasecmp(argv[i], "--game") == 0) {
            if (i < *argc + 1) {
                val = argv[i + 1];
                for (i = 0; i < harness_game_config.game_dirs_count; i++) {
                    if (strcmp(harness_game_config.game_dirs[i].name, val) == 0) {
                        safe_strcpy(harness_game_config.selected_dir, harness_game_config.game_dirs[i].directory);
                        break;
                    }
                }
                if (i == harness_game_config.game_dirs_count) {
                    LOG_PANIC2("Failed to find game %s", val);
                }
                consumed = 2;
            }
        } else if (strcasecmp(argv[i], "--dir") == 0) {
            if (i < *argc + 1) {
                safe_strcpy(harness_game_config.selected_dir, argv[i + 1]);
                consumed = 2;
            }
        } else if (strcasecmp(argv[i], "--cdcheck") == 0) {
            harness_game_config.enable_cd_check = 1;
            consumed = 1;
        } else if (strstr(argv[i], "--debug=") != NULL) {
            char* s = strstr(argv[i], "=");
            harness_debug_level = atoi(s + 1);
            LOG_INFO2("debug level set to %d", harness_debug_level);
            consumed = 1;
        } else if (strstr(argv[i], "--physics-step-time=") != NULL) {
            // backwards compat, see `physics-per-frame`
            int val;
            char* s = strstr(argv[i], "=");
            val = atoi(s + 1);
            harness_game_config.physics_per_frame = val < PHYSICS_STEP_TIME;
            if (harness_game_config.physics_per_frame) {
                LOG_INFO("Physics per frame enabled");
            }
            consumed = 1;
#ifdef DETHRACE_FIX_BUGS
        } else if (strcasecmp(argv[i], "--physics-per-frame") == 0) {
            harness_game_config.physics_per_frame = 1;
            LOG_INFO("Physics per frame enabled");
            consumed = 1;
#endif
        } else if (strstr(argv[i], "--fps=") != NULL) {
            char* s = strstr(argv[i], "=");
            harness_game_config.fps = atoi(s + 1);
            LOG_INFO2("FPS limiter set to %f", harness_game_config.fps);
            consumed = 1;
        } else if (strcasecmp(argv[i], "--freeze-timer") == 0) {
            LOG_INFO("Timer frozen");
            harness_game_config.freeze_timer = 1;
            consumed = 1;
        } else if (strcasecmp(argv[i], "--no-signal-handler") == 0) {
            LOG_INFO("Don't install the signal handler");
            harness_game_config.install_signalhandler = 0;
            consumed = 1;
        } else if (strstr(argv[i], "--demo-timeout=") != NULL) {
            char* s = strstr(argv[i], "=");
            harness_game_config.demo_timeout = atoi(s + 1) * 1000;
            LOG_INFO2("Demo timeout set to %d milliseconds", harness_game_config.demo_timeout);
            consumed = 1;
        } else if (strcasecmp(argv[i], "--i-am-cheating") == 0) {
            gI_am_cheating = 0xa11ee75d;
            consumed = 1;
        } else if (strcasecmp(argv[i], "--enable-diagnostics") == 0) {
            harness_game_config.enable_diagnostics = 1;
            consumed = 1;
        } else if (strstr(argv[i], "--volume-multiplier=") != NULL) {
            char* s = strstr(argv[i], "=");
            harness_game_config.volume_multiplier = atof(s + 1);
            LOG_INFO2("Volume multiplier set to %f", harness_game_config.volume_multiplier);
            consumed = 1;
        } else if (strcasecmp(argv[i], "--full-screen") == 0) {
            // option left for backwards compatibility
            harness_game_config.start_full_screen = 1;
            consumed = 1;
        } else if (strcasecmp(argv[i], "--window") == 0) {
            harness_game_config.start_full_screen = 0;
            consumed = 1;
        } else if (strcasecmp(argv[i], "--gore-check") == 0) {
            harness_game_config.gore_check = 1;
            consumed = 1;
        } else if (strcasecmp(argv[i], "--sound-options") == 0) {
            harness_game_config.sound_options = 1;
            consumed = 1;
        } else if (strcasecmp(argv[i], "--opengl") == 0) {
            harness_game_config.opengl_3dfx_mode = 1;
            consumed = 1;
        } else if (strcasecmp(argv[i], "--game-completed") == 0) {
            harness_game_config.game_completed = 1;
            consumed = 1;
        } else if (strcasecmp(argv[i], "--no-bind") == 0) {
            harness_game_config.no_bind = 1;
            consumed = 1;
        } else if (strstr(argv[i], "--network-adapter-name") != NULL) {
            if (i < *argc + 1) {
                safe_strcpy(harness_game_config.network_adapter_name, argv[i + 1]);
                consumed = 2;
            }
        } else if (strcasecmp(argv[i], "--platform") == 0) {
            if (i < *argc + 1) {
                safe_strcpy(harness_game_config.platform_name, argv[i + 1]);
                consumed = 2;
            }
        }

        if (consumed > 0) {
            // shift args downwards
            for (j = i; j < *argc - consumed; j++) {
                argv[j] = argv[j + consumed];
            }
            *argc -= consumed;
        } else {
            i += 1;
        }
    }

    return 0;
}

static int ParseWheelInt(const char* value, int min, int max, int fallback) {
    char* end;
    long number = strtol(value, &end, 10);
    return end != value && *end == '\0' && number >= min && number <= max ? (int)number : fallback;
}

static void ParseCarSetting(const char* name, const char* value) {
    if (strcmp(name, "TractionControl") == 0) {
        harness_game_config.traction_control = ParseWheelInt(value, 0, 1, harness_game_config.traction_control);
    } else if (strcmp(name, "TransmissionMode") == 0) {
        harness_game_config.transmission_mode = ParseWheelInt(value, eTransmission_arcade,
            eTransmission_count - 1, harness_game_config.transmission_mode);
    }
}

static int ParseCarMenuSetting(void* user, const char* section, const char* name, const char* value) {
    if (strcmp(section, "Car") == 0) {
        ParseCarSetting(name, value);
    }
    return 1;
}

static void CarSettingsPath(char* path) {
    if (OS_GetPrefPath(path, "dethrace") != 0) {
        strcpy(path, "./");
    }
    strcat(path, "car-settings.ini");
}

static void LoadCarSettings(void) {
    char path[MAX_PATH + sizeof("car-settings.ini")];
    CarSettingsPath(path);
    ini_parse(path, ParseCarMenuSetting, NULL);
}

int Harness_SaveCarSettings(int traction_control, tTransmission_mode transmission_mode) {
    char path[MAX_PATH + sizeof("car-settings.ini")];
    char temp_path[sizeof(path) + sizeof(".tmp")];
    FILE* file;
    int written;

    CarSettingsPath(path);
    snprintf(temp_path, sizeof(temp_path), "%s.tmp", path);
    file = fopen(temp_path, "w");
    if (file == NULL) {
        return 0;
    }
    written = fprintf(file, "; Saved by the in-game Car Settings screen.\n[Car]\nTractionControl = %d\nTransmissionMode = %d\n",
        traction_control, (int)transmission_mode) >= 0;
    if (fclose(file) != 0 || !written || !OS_ReplaceFile(temp_path, path)) {
        remove(temp_path);
        LOG_WARN2("Could not save car settings to %s", path);
        return 0;
    }
    harness_game_config.traction_control = traction_control;
    harness_game_config.transmission_mode = transmission_mode;
    return 1;
}

static int ParseWheelFFBRate(const char* value, int fallback) {
    int rate = ParseWheelInt(value, kWheelFFBBaseHz, kWheelFFBMaxHz, fallback);
    return rate % kWheelFFBBaseHz == 0 ? rate : fallback;
}

static int ParseWheelGainSetting(const char* name, const char* value) {
    if (strcmp(name, "FFBGainPercent") == 0) {
        wheel_ini_ffb.gain = ParseWheelInt(value, 0, kWheelFFBMaxGainPercent, wheel_ini_ffb.gain);
    } else if (strcmp(name, "FFBDriveGain") == 0) {
        wheel_ini_ffb.legacy_drive = ParseWheelInt(value, 10, kWheelFFBMaxGainPercent, wheel_ini_ffb.legacy_drive);
    } else if (strcmp(name, "FFBGain") == 0) {
        wheel_ini_ffb.legacy_output = ParseWheelInt(value, 0, 100, wheel_ini_ffb.legacy_output);
    } else {
        return 0;
    }
    return 1;
}

#define WHEEL_SETTING(label, key, field, min, max, step) { label, key, min, max, step, offsetof(tHarness_game_config, field) }
const tWheel_setting gWheel_settings[kWheelSettingsCount] = {
    WHEEL_SETTING("Force feedback", "FFBEnabled", wheel_ffb_enabled, 0, 1, 1),
    WHEEL_SETTING("FFB gain", "FFBGainPercent", wheel_ffb_gain, 0, kWheelFFBMaxGainPercent, 1),
    WHEEL_SETTING("FFB interpolation", "FFBInterpolationHz", wheel_ffb_interpolation_hz, kWheelFFBBaseHz, kWheelFFBMaxHz, kWheelFFBBaseHz),
    WHEEL_SETTING("FFB meter", "FFBMeter", wheel_ffb_meter, 0, 1, 1),
    WHEEL_SETTING("Invert FFB", "InvertFFB", wheel_ffb_invert, 0, 1, 1),
    WHEEL_SETTING("Driver rotation", "RotationDegrees", wheel_rotation_degrees, 1, 10000, 10),
    WHEEL_SETTING("In-game rotation", "SteeringLockDegrees", wheel_lock_degrees, 1, 10000, 10),
    WHEEL_SETTING("Soft lock", "SoftLock", wheel_soft_lock, 0, 1, 1),
    WHEEL_SETTING("Soft lock gain", "SoftLockGain", wheel_soft_lock_gain, 0, kWheelSoftLockMaxGain, 1),
    WHEEL_SETTING("Soft lock wall", "SoftLockWallDegrees", wheel_soft_lock_wall_degrees, 1, 90, 1),
};
#undef WHEEL_SETTING

static int* WheelSettingValue(int index) {
    return (int*)((char*)&harness_game_config + gWheel_settings[index].offset);
}

void Harness_GetWheelSettings(int values[kWheelSettingsCount]) {
    int i;
    for (i = 0; i < kWheelSettingsCount; ++i) {
        int value = *WheelSettingValue(i);
        values[i] = value > gWheel_settings[i].max ? gWheel_settings[i].max : value;
    }
}

static void WheelSettingsPath(char* path) {
    if (OS_GetPrefPath(path, "dethrace") != 0) {
        strcpy(path, "./");
    }
    strcat(path, "wheel-settings.ini");
}

static void ParseWheelButtonSetting(const char* name, const char* value) {
    int i;
    for (i = 0; i < kWheelButtonCount; ++i) {
        if (strcmp(name, gWheel_button_actions[i].ini_key) == 0) {
            char* end_index;
            char* end_mask;
            long index = strtol(value, &end_index, 10);
            long mask;
            tWheel_button_binding* binding = &harness_game_config.wheel_buttons[i];
            if (end_index == value || *end_index != ',' || index < 0 || index > 255) {
                return;
            }
            mask = strtol(end_index + 1, &end_mask, 10);
            if (end_mask == end_index + 1 || *end_mask != ',' || end_mask[1] == '\0'
                || (mask != 0 && mask != 1 && mask != 2 && mask != 4 && mask != 8)) {
                return;
            }
            binding->index = (int)index;
            binding->hat_mask = (int)mask;
            safe_strcpy(binding->device, end_mask + 1);
            return;
        }
    }
}

static int ParseWheelMenuSetting(void* user, const char* section, const char* name, const char* value) {
    int i;
    if (strcmp(section, "Wheel") == 0) {
        if (ParseWheelGainSetting(name, value)) {
            return 1;
        }
        for (i = 0; i < kWheelSettingsCount; ++i) {
            if (strcmp(gWheel_settings[i].ini_key, name) == 0) {
                int* setting = WheelSettingValue(i);
                if (setting == &harness_game_config.wheel_ffb_interpolation_hz) {
                    *setting = ParseWheelFFBRate(value, *setting);
                } else {
                    *setting = ParseWheelInt(value, gWheel_settings[i].min, gWheel_settings[i].max, *setting);
                }
                break;
            }
        }
    } else if (strcmp(section, "ButtonBindings") == 0) {
        ParseWheelButtonSetting(name, value);
    } else {
        for (i = 0; i < eWheel_control_count; ++i) {
            tWheel_axis_config* axis = &harness_game_config.wheel_axes[i];
            if (strcmp(section, wheel_control_names[i]) != 0) {
                continue;
            }
            if (strcmp(name, "Device") == 0) {
                safe_strcpy(axis->device, value);
            } else if (strcmp(name, "Axis") == 0) {
                axis->axis = ParseWheelInt(value, -1, 255, axis->axis);
                wheel_binding_overrides |= 1u << i;
            } else if (strcmp(name, "Min") == 0) {
                axis->min = ParseWheelInt(value, -32768, 32767, axis->min);
            } else if (strcmp(name, "Max") == 0) {
                axis->max = ParseWheelInt(value, -32768, 32767, axis->max);
            } else if (strcmp(name, "Invert") == 0) {
                axis->invert = strcmp(value, "1") == 0;
            } else if (i == eWheel_steering && strcmp(name, "Center") == 0) {
                harness_game_config.wheel_steering_center = ParseWheelInt(value, -32768, 32767, harness_game_config.wheel_steering_center);
            }
            break;
        }
    }
    return 1;
}

static void EnableMenuBindings(void) {
    int i;
    harness_game_config.wheel_enabled = wheel_enabled_in_ini;
    for (i = 0; i < eWheel_control_count; ++i) {
        if ((wheel_binding_overrides & (1u << i)) && harness_game_config.wheel_axes[i].axis >= 0) {
            harness_game_config.wheel_enabled = 1;
        }
    }
}

void Harness_GetWheelBindings(tWheel_bindings* bindings) {
    memcpy(bindings->axes, harness_game_config.wheel_axes, sizeof(bindings->axes));
    bindings->steering_center = harness_game_config.wheel_steering_center;
    bindings->overrides = wheel_binding_overrides;
}

static void LoadWheelMenuSettings(void) {
    char path[MAX_PATH + sizeof("wheel-settings.ini")];
    WheelSettingsPath(path);
    ini_parse(path, ParseWheelMenuSetting, NULL);
    EnableMenuBindings();
}

int Harness_SaveWheelSettings(const int values[kWheelSettingsCount], const tWheel_bindings* bindings,
    const tWheel_button_binding buttons[kWheelButtonCount]) {
    char path[MAX_PATH + sizeof("wheel-settings.ini")];
    char temp_path[sizeof(path) + sizeof(".tmp")];
    FILE* file;
    int i;
    int written;

    WheelSettingsPath(path);
    snprintf(temp_path, sizeof(temp_path), "%s.tmp", path);
    file = fopen(temp_path, "w");
    if (file == NULL) {
        return 0;
    }
    fputs("; Saved by the in-game Wheel Settings screen.\n[Wheel]\n", file);
    for (i = 0; i < kWheelSettingsCount; ++i) {
        fprintf(file, "%s = %d\n", gWheel_settings[i].ini_key, values[i]);
    }
    for (i = 0; i < eWheel_control_count; ++i) {
        const tWheel_axis_config* axis = &bindings->axes[i];
        if (!(bindings->overrides & (1u << i))) {
            continue;
        }
        fprintf(file, "\n[%s]\nDevice = %s\nAxis = %d\nMin = %d\nMax = %d\nInvert = %d\n",
            wheel_control_names[i], axis->device, axis->axis, axis->min, axis->max, axis->invert);
        if (i == eWheel_steering) {
            fprintf(file, "Center = %d\n", bindings->steering_center);
        }
    }
    fputs("\n[ButtonBindings]\n", file);
    for (i = 0; i < kWheelButtonCount; ++i) {
        if (buttons[i].index >= 0) {
            fprintf(file, "%s = %d,%d,%s\n", gWheel_button_actions[i].ini_key,
                buttons[i].index, buttons[i].hat_mask, buttons[i].device);
        }
    }
    written = !ferror(file);
    if (fclose(file) != 0 || !written || !OS_ReplaceFile(temp_path, path)) {
        remove(temp_path);
        LOG_WARN2("Could not save wheel settings to %s", path);
        return 0;
    }
    for (i = 0; i < kWheelSettingsCount; ++i) {
        *WheelSettingValue(i) = values[i];
    }
    wheel_binding_overrides = bindings->overrides;
    memcpy(harness_game_config.wheel_axes, bindings->axes, sizeof(bindings->axes));
    memcpy(harness_game_config.wheel_buttons, buttons, sizeof(harness_game_config.wheel_buttons));
    harness_game_config.wheel_steering_center = bindings->steering_center;
    EnableMenuBindings();
    ValidateWheelAxes();
    return 1;
}

static void ParseWheelSetting(const char* name, const char* value) {
    int i;

    if (ParseWheelGainSetting(name, value)) {
        return;
    }
    if (strcmp(name, "Enabled") == 0) {
        harness_game_config.wheel_enabled = strcmp(value, "1") == 0;
    } else if (strcmp(name, "RotationDegrees") == 0) {
        harness_game_config.wheel_rotation_degrees = ParseWheelInt(value, 1, 10000, 900);
    } else if (strcmp(name, "SteeringLockDegrees") == 0) {
        harness_game_config.wheel_lock_degrees = ParseWheelInt(value, 1, 10000, 540);
    } else if (strcmp(name, "SteeringCenter") == 0) {
        harness_game_config.wheel_steering_center = ParseWheelInt(value, -32768, 32767, 0);
    } else if (strcmp(name, "FFBEnabled") == 0) {
        harness_game_config.wheel_ffb_enabled = strcmp(value, "1") == 0;
    } else if (strcmp(name, "FFBInterpolationHz") == 0) {
        harness_game_config.wheel_ffb_interpolation_hz = ParseWheelFFBRate(value, harness_game_config.wheel_ffb_interpolation_hz);
    } else if (strcmp(name, "FFBMeter") == 0) {
        harness_game_config.wheel_ffb_meter = strcmp(value, "0") != 0;
    } else if (strcmp(name, "InvertFFB") == 0) {
        harness_game_config.wheel_ffb_invert = strcmp(value, "1") == 0;
    } else if (strcmp(name, "FFBTelemetry") == 0) {
        harness_game_config.wheel_ffb_telemetry = strcmp(value, "1") == 0;
    } else if (strcmp(name, "SoftLock") == 0) {
        harness_game_config.wheel_soft_lock = strcmp(value, "1") == 0;
    } else if (strcmp(name, "SoftLockGain") == 0) {
        harness_game_config.wheel_soft_lock_gain = ParseWheelInt(value, 0, 100, 12);
    } else if (strcmp(name, "SoftLockWallDegrees") == 0) {
        harness_game_config.wheel_soft_lock_wall_degrees = ParseWheelInt(value, 1, 90, 25);
    } else {
        for (i = 0; i < eWheel_control_count; ++i) {
            tWheel_axis_config* axis = &harness_game_config.wheel_axes[i];
            size_t length = strlen(wheel_control_names[i]);
            if (strncmp(name, wheel_control_names[i], length) == 0) {
                const char* suffix = name + length;
                if (strcmp(suffix, "Device") == 0) {
                    safe_strcpy(axis->device, value);
                } else if (strcmp(suffix, "Axis") == 0) {
                    axis->axis = ParseWheelInt(value, -1, 255, -1);
                } else if (strcmp(suffix, "Min") == 0) {
                    axis->min = ParseWheelInt(value, -32768, 32767, -32768);
                } else if (strcmp(suffix, "Max") == 0) {
                    axis->max = ParseWheelInt(value, -32768, 32767, 32767);
                }
                break;
            }
            if (strncmp(name, "Invert", 6) == 0 && strcmp(name + 6, wheel_control_names[i]) == 0) {
                axis->invert = strcmp(value, "1") == 0;
                break;
            }
        }
    }
}

static int Harness_Ini_Callback(void* user, const char* section, const char* name, const char* value) {
    int i;
    float f;

#define MATCH(s, n) strcmp(section, s) == 0 && strcmp(name, n) == 0
#define MATCH_NAME(s, n) strcmp(name, s) == 0

    if (strcmp(section, "Games") == 0) {
        safe_strcpy(harness_game_config.game_dirs[harness_game_config.game_dirs_count].name, name);
        safe_strcpy(harness_game_config.game_dirs[harness_game_config.game_dirs_count].directory, value);
        harness_game_config.game_dirs_count++;
    }

    else if (MATCH("General", "CdCheck")) {
        harness_game_config.enable_cd_check = (value[0] == '1');
    } else if (MATCH("General", "GoreCheck")) {
        harness_game_config.gore_check = (value[0] == '1');
    } else if (MATCH("General", "FPSLimit")) {
        i = atoi(value);
        harness_game_config.fps = i;
    } else if (MATCH("General", "DemoTimeout")) {
        i = atoi(value);
        harness_game_config.demo_timeout = i * 1000;
    } else if (MATCH("General", "Windowed")) {
        harness_game_config.start_full_screen = (value[0] == '0');
    } else if (MATCH("General", "Emulate3DFX")) {
        harness_game_config.opengl_3dfx_mode = (value[0] == '1');
    } else if (MATCH("General", "DefaultGame")) {
        safe_strcpy(harness_game_config.default_game, value);
    } else if (MATCH("General", "BoringMode")) {
        gSausage_override = (value[0] == '1');
    } else if (MATCH("General", "Hires")) {
        gGraf_spec_index = (value[0] == '1');
    } else if (MATCH("General", "PhysicsPerFrame")) {
        harness_game_config.physics_per_frame = (value[0] == '1');
    } else if (MATCH("General", "TractionControl") || MATCH("General", "TransmissionMode") || strcmp(section, "Car") == 0) {
        ParseCarSetting(name, value);
    }

    else if (MATCH("Cheats", "EditMode")) {
        if (value[0] == '1') {
            gI_am_cheating = 0xa11ee75d;
        }
    } else if (MATCH("Cheats", "FreezeTimer")) {
        harness_game_config.freeze_timer = (value[0] == '1');
    } else if (MATCH("Cheats", "GameCompleted")) {
        harness_game_config.game_completed = (value[0] == '1');
    }

    else if (MATCH("Sound", "Enabled")) {
        // gSound_override=1 means sound is disabled
        gSound_override = (value[0] == '0');
    } else if (MATCH("Sound", "SoundOptionsScreen")) {
        harness_game_config.sound_options = (value[0] == '1');
    } else if (MATCH("Sound", "VolumeMultiplier")) {
        f = atof(value);
        harness_game_config.volume_multiplier = f;
    }

    else if (MATCH("Network", "AdapterName")) {
        safe_strcpy(harness_game_config.network_adapter_name, value);
    }

    else if (strcmp(section, "Wheel") == 0) {
        ParseWheelSetting(name, value);
    }

    else if (MATCH("Developers", "Diagnostics")) {
        harness_game_config.enable_diagnostics = (value[0] == '1');
    } else if (MATCH("Developers", "PhysicsStepTime")) {
        // backwards compat, see `PhysicsPerFrame`
        i = atoi(value);
        harness_game_config.physics_per_frame = i < PHYSICS_STEP_TIME;
    } else if (MATCH("Developers", "InstallSignalHandler")) {
        harness_game_config.install_signalhandler = (value[0] == '1');
    }

    else {
        // unknown section/name
    }

    return 1;
}

static void ValidateWheelAxes(void) {
    int i;
    for (i = 0; i < eWheel_control_count; ++i) {
        tWheel_axis_config* axis = &harness_game_config.wheel_axes[i];
        if (axis->axis >= 0 && (axis->min >= axis->max
                || (i == eWheel_steering && (harness_game_config.wheel_steering_center <= axis->min
                    || harness_game_config.wheel_steering_center >= axis->max)))) {
            LOG_WARN2("Invalid Wheel calibration for %s", wheel_control_names[i]);
            axis->axis = -1;
        }
    }

}

int Harness_ProcessIniFile(void) {
    int i;
    char path[1024];

    if (OS_GetPrefPath(path, "dethrace")) {
        strcpy(path, "./");
    }
    strcat(path, "dethrace.ini");
    LOG_INFO2("Loading ini file %s", path);

    if (ini_parse(path, Harness_Ini_Callback, NULL) < 0) {
        LOG_DEBUG2("Failed to load config file %s", path);
        return 1;
    }

    // set default game dir
    if (harness_game_config.game_dirs_count > 0) {
        if (strlen(harness_game_config.default_game) > 0) {
            for (i = 0; i < harness_game_config.game_dirs_count; i++) {
                if (strcmp(harness_game_config.game_dirs[i].name, harness_game_config.default_game) == 0) {
                    safe_strcpy(harness_game_config.selected_dir, harness_game_config.game_dirs[i].directory);
                    break;
                }
            }
            // if no default found, and we have some game dirs, default to first one
            if (i == harness_game_config.game_dirs_count) {
                safe_strcpy(harness_game_config.selected_dir, harness_game_config.game_dirs[i].directory);
            }
        }
    }

    return 0;
}

// Filesystem hooks
FILE* Harness_Hook_fopen(const char* pathname, const char* mode) {
    return OS_fopen(pathname, mode);
}

// Localization
int Harness_Hook_isalnum(int c) {
    int i;
    if (harness_game_info.localization == eGameLocalization_polish) {
        // Polish diacritic letters in Windows-1250
        unsigned char letters[] = { 140, 143, 156, 159, 163, 165, 175, 179, 185, 191, 198, 202, 209, 211, 230, 234, 241, 243 };
        for (i = 0; i < (int)sizeof(letters); i++) {
            if ((unsigned char)c == letters[i]) {
                return 1;
            }
        }
    }
    if (harness_game_info.localization == eGameLocalization_french) {
        // French diacritic letters in Windows-1252
        unsigned char letters[] = { 140, 156, 159, 192, 194, 198, 199, 200, 201, 202, 203, 206, 207, 212, 217, 219, 220, 224, 226, 230, 231, 232, 233, 234, 235, 238, 239, 244, 249, 251, 252, 255 };
        for (i = 0; i < (int)sizeof(letters); i++) {
            if ((unsigned char)c == letters[i]) {
                return 1;
            }
        }
    }

    return isalnum(c);
}

// For physics-per-frame. We are calling some functions more often (like SkidNoise), so need to reduce the probability
// that each call does something to end up with visually similar behavior
int Harness_Hook_ScaleProbabilityWithDt(int min_inclusive, int max_inclusive, br_scalar dt_seconds) {
    br_scalar scaled_probability;
    br_scalar step_seconds;
    br_scalar step_ratio;
    int range;

    range = max_inclusive - min_inclusive + 1;
    if (range <= 0) {
        return 0;
    }
    step_seconds = PHYSICS_STEP_TIME / 1000.0f;
    step_ratio = 1.0f;
    if (dt_seconds > 0.0f && dt_seconds < step_seconds) {
        step_ratio = dt_seconds / step_seconds;
    }
    scaled_probability = step_ratio / range;
    return (rand() / (float)RAND_MAX) < scaled_probability;
}

// For physics-per-frame. We are calling some functions more often (like CreateSparks), so need to reduce
// the number of things that each call emits to end up with visually similar behavior
int Harness_Hook_ScaleEmissionCountWithDt(float count, float dt_seconds) {
    float step_ratio;
    float scaled_count;
    float random_unit;
    int emission_count;

    step_ratio = 1.0f;
    if (dt_seconds > 0.0f) {
        step_ratio = dt_seconds / (PHYSICS_STEP_TIME / 1000.0f);
    }
    if (step_ratio < 0.0f) {
        step_ratio = 0.0f;
    } else if (step_ratio > 1.0f) {
        step_ratio = 1.0f;
    }

    scaled_count = count * step_ratio;
    emission_count = (int)scaled_count;
    random_unit = rand() / (float)RAND_MAX;
    if (random_unit < scaled_count - emission_count) {
        emission_count++;
    }
    return emission_count;
}
