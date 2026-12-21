#include "options.h"
#include "brender.h"
#include "brucetrk.h"
#include "car.h"
#include "controls.h"
#include "depth.h"
#include "displays.h"
#include "dr_types.h"
#include "drmem.h"
#include "errors.h"
#include "flicplay.h"
#include "globvars.h"
#include "globvrpb.h"
#include "grafdata.h"
#include "graphics.h"
#include "harness/config.h"
#include "harness/hooks.h"
#include "harness/trace.h"
#include "input.h"
#include "intrface.h"
#include "loading.h"
#include "network.h"
#include "pd/sys.h"
#include "sound.h"
#include "spark.h"
#include "utility.h"
#include "world.h"
#include <stdlib.h>
#include <string.h>

// GLOBAL: CARM95 0x00519ad8
int gKey_defns[18] = { 48, 49, 46, 47, 53, 44, 59, 57, 55, 45, 50, 51, 52, 56, 62, 63, 64, 66 };

// GLOBAL: CARM95 0x00519b20
tRadio_bastards gRadio_bastards__options[13] = {
    // suffix added to avoid duplicate symbol
    { 4, 36, 0, { 132, 175, 221, 253, 0 } },
    { 3, 45, 0, { 132, 157, 217, 0, 0 } },
    { 3, 54, 0, { 132, 183, 236, 0, 0 } },
    { 3, 67, 0, { 132, 194, 234, 0, 0 } },
    { 3, 76, 0, { 132, 194, 234, 0, 0 } },
    { 4, 89, 0, { 132, 176, 204, 246, 0 } },
    { 4, 98, 0, { 132, 176, 204, 246, 0 } },
    { 2, 111, 0, { 132, 158, 0, 0, 0 } },
    { 2, 120, 0, { 132, 158, 0, 0, 0 } },
    { 2, 129, 0, { 132, 158, 0, 0, 0 } },
    { 2, 138, 0, { 132, 158, 0, 0, 0 } },
    { 3, 150, 0, { 132, 164, 207, 0, 0 } },
    { 4, 153, 0, { 177, 199, 220, 242, 0 } },
};

// GLOBAL: CARM95 0x0053d1d4
int gKey_count;

// GLOBAL: CARM95 0x0053d1d0
int gLast_graph_sel__options; // suffix added to avoid duplicate symbol

// GLOBAL: CARM95 0x0053d2f0
char* gKey_names[125];

// GLOBAL: CARM95 0x0053d4e4
int gPending_entry;

// GLOBAL: CARM95 0x0053d2ec
tInterface_spec* gThe_interface_spec__options; // suffix added to avoid duplicate symbol

// GLOBAL: CARM95 0x0053d1e0
int gOrig_key_mapping[67];

// GLOBAL: CARM95 0x0053d1d8
br_pixelmap* gDials_pix;

// GLOBAL: CARM95 0x0053d4e8
int gCurrent_key;

// IDA: void __usercall DrawDial(int pWhich_one@<EAX>, int pWhich_stage@<EDX>)
// FUNCTION: CARM95 0x0049990d
void DrawDial(int pWhich_one, int pWhich_stage) {

    RemoveTransientBitmaps(1);
    DRPixelmapRectangleMaskedCopy(gBack_screen,
        gCurrent_graf_data->dial__x[pWhich_one],
        gCurrent_graf_data->dial__y[pWhich_one],
        gDials_pix,
        0,
        pWhich_stage * 64,
        gDials_pix->width,
        64);
    ProcessFlicQueue(gFrame_period);
    DoMouseCursor();
    PDScreenBufferSwap(0);
}

// IDA: void __usercall MoveDialFromTo(int pWhich_one@<EAX>, int pOld_stage@<EDX>, int pNew_stage@<EBX>)
// FUNCTION: CARM95 0x0049998a
void MoveDialFromTo(int pWhich_one, int pOld_stage, int pNew_stage) {
    tS32 time_diff;
    tU32 start_time;

    DrawDial(pWhich_one, pOld_stage);
    start_time = PDGetTotalTime();
    while ((time_diff = PDGetTotalTime() - start_time) < 100) {
        DrawDial(pWhich_one, pOld_stage + (pNew_stage - pOld_stage) * time_diff / 100);
    }
    DrawDial(pWhich_one, pNew_stage);

    start_time = PDGetTotalTime();
    DrawDial(pWhich_one, pNew_stage < 24 ? pNew_stage + 1 : 22);
    while (PDGetTotalTime() - start_time < 20) {
    }

    start_time = PDGetTotalTime();
    DrawDial(pWhich_one, pNew_stage != 0 ? pNew_stage - 1 : pNew_stage + 2);
    while (PDGetTotalTime() - start_time < 20) {
    }

    start_time = PDGetTotalTime();
    DrawDial(pWhich_one, pNew_stage < 24 ? pNew_stage + 1 : 22);
    while (PDGetTotalTime() - start_time < 20) {
    }

    start_time = PDGetTotalTime();
    DrawDial(pWhich_one, pNew_stage);
    while (PDGetTotalTime() - start_time < 20) {
    }

    start_time = PDGetTotalTime();
    DrawDial(pWhich_one, pNew_stage != 0 ? pNew_stage - 1 : pNew_stage + 2);
    while (PDGetTotalTime() - start_time < 20) {
    }
    DrawDial(pWhich_one, pNew_stage);
}

// IDA: void __cdecl SoundOptionsStart()
// FUNCTION: CARM95 0x004998c0
void SoundOptionsStart(void) {

    DrawDial(0, 0);
    DrawDial(1, 0);
    MoveDialFromTo(0, 0, 4 * gProgram_state.music_volume);
    MoveDialFromTo(1, 0, 4 * gProgram_state.effects_volume);
}

// IDA: int __usercall SoundOptionsDone@<EAX>(int pCurrent_choice@<EAX>, int pCurrent_mode@<EDX>, int pGo_ahead@<EBX>, int pEscaped@<ECX>, int pTimed_out)
// FUNCTION: CARM95 0x00499b6c
int SoundOptionsDone(int pCurrent_choice, int pCurrent_mode, int pGo_ahead, int pEscaped, int pTimed_out) {

    MoveDialFromTo(0, 4 * gProgram_state.music_volume, 0);
    MoveDialFromTo(1, 4 * gProgram_state.effects_volume, 0);
    return pCurrent_choice;
}

// IDA: int __usercall SoundOptionsLeft@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x00499ba9
int SoundOptionsLeft(int* pCurrent_choice, int* pCurrent_mode) {
    int old_value;
    int* the_value;

    if (*pCurrent_choice != 2) {

        the_value = (*pCurrent_choice == 0) ? &gProgram_state.music_volume : &gProgram_state.effects_volume;
        old_value = *the_value;
        *the_value -= 1;
        if (*the_value < 0) {
            *the_value = 0;
        }
        SetSoundVolumes();
        DRS3StartSound(gEffects_outlet, 3000);
        MoveDialFromTo(*pCurrent_choice, 4 * old_value, 4 * *the_value);
    }
    return 0;
}

// IDA: int __usercall SoundOptionsRight@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x00499c49
int SoundOptionsRight(int* pCurrent_choice, int* pCurrent_mode) {
    int old_value;
    int* the_value;

    if (*pCurrent_choice != 2) {
        the_value = (*pCurrent_choice == 0) ? &gProgram_state.music_volume : &gProgram_state.effects_volume;
        old_value = *the_value;
        *the_value += 1;
        if (*the_value > 6) {
            *the_value = 6;
        }
        SetSoundVolumes();
        DRS3StartSound(gEffects_outlet, 3000);
        MoveDialFromTo(*pCurrent_choice, 4 * old_value, 4 * *the_value);
    }
    return 0;
}

// IDA: int __usercall SoundClick@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>, int pX_offset@<EBX>, int pY_offset@<ECX>)
// FUNCTION: CARM95 0x00499ce9
int SoundClick(int* pCurrent_choice, int* pCurrent_mode, int pX_offset, int pY_offset) {
    float x_delta;
    float y_delta;
    float angle;
    int old_value;
    int* the_value;

#define ANGLE_RANGE_START (20 * PI / 360)
#define ANGLE_RANGE_END (340 * PI / 360)

    x_delta = pX_offset - gCurrent_graf_data->dial__x_centre;
    y_delta = gCurrent_graf_data->dial__y_centre - pY_offset;
    if (y_delta > 0.f) {
        angle = x_delta != 0.f ? atan(y_delta / x_delta) : PI / 2;
        if (angle < 0.f) {
            angle += PI;
        }
        if (angle > ANGLE_RANGE_START && angle < ANGLE_RANGE_END) {
            the_value = (*pCurrent_choice == 0) ? &gProgram_state.music_volume : &gProgram_state.effects_volume;
            old_value = *the_value;
            *the_value = (ANGLE_RANGE_END - angle + 0.23300145514124296) / 0.4660029102824859;
            if (*the_value > 6) {
                *the_value = 6;
            } else if (*the_value < 0) {
                *the_value = 0;
            }
            if (*the_value != old_value) {
                SetSoundVolumes();
                if (old_value < *the_value) {
                    DRS3StartSound(gEffects_outlet, 3000);
                } else {
                    DRS3StartSound(gEffects_outlet, 3000);
                }
                MoveDialFromTo(*pCurrent_choice, 4 * old_value, 4 * *the_value);
            }
        }
    }
    return 0;
}

// IDA: void __cdecl DoSoundOptions()
// FUNCTION: CARM95 0x0049b7bf
void DoSoundOptions(void) {
    // GLOBAL: CARM95 0x00519cc0
    static tFlicette flicker_on[3] = {
        { 156, { 26, 52 }, { 21, 50 } },
        { 156, { 155, 310 }, { 88, 211 } },
        { 43, { 38, 76 }, { 153, 367 } },
    };
    // GLOBAL: CARM95 0x00519d00
    static tFlicette flicker_off[3] = {
        { 155, { 26, 52 }, { 21, 50 } },
        { 155, { 155, 310 }, { 88, 211 } },
        { 42, { 38, 76 }, { 153, 367 } },
    };
    // GLOBAL: CARM95 0x00519d40
    static tFlicette push[3] = {
        { 156, { 26, 52 }, { 21, 50 } },
        { 156, { 155, 310 }, { 88, 211 } },
        { 43, { 38, 76 }, { 153, 367 } },
    };
    // GLOBAL: CARM95 0x00519d80
    static tMouse_area mouse_areas[3] = {
        { { 26, 52 }, { 21, 50 }, { 144, 288 }, { 97, 233 }, 0, 0, 0, SoundClick },
        { { 155, 310 }, { 88, 211 }, { 273, 546 }, { 164, 394 }, 1, 0, 0, SoundClick },
        { { 38, 76 }, { 153, 367 }, { 101, 202 }, { 173, 415 }, 2, 0, 0, NULL },
    };
    // GLOBAL: CARM95 0x00519e10
    static tInterface_spec interface_spec = {
        0,
        150,
        0,
        0,
        0,
        0,
        1,
        { -1, 0 },
        { 0, 0 },
        { 0, 0 },
        { 0, 0 },
        { SoundOptionsLeft, NULL },
        { -1, 0 },
        { 0, 0 },
        { 0, 0 },
        { 0, 0 },
        { SoundOptionsRight, NULL },
        { -1, 0 },
        { -1, 0 },
        { 0, 0 },
        { 2, 0 },
        { NULL, NULL },
        { -1, 0 },
        { 1, 0 },
        { 0, 0 },
        { 2, 0 },
        { NULL, NULL },
        { 1, 1 },
        { NULL, NULL },
        { 1, 1 },
        { NULL, NULL },
        NULL,
        NULL,
        0,
        NULL,
        SoundOptionsStart,
        SoundOptionsDone,
        0,
        { 0, 0 },
        NULL,
        2,
        1,
        COUNT_OF(flicker_on),
        flicker_on,
        flicker_off,
        push,
        COUNT_OF(mouse_areas),
        mouse_areas,
        0,
        NULL,
    };
    int result;

    result = DoInterfaceScreen(&interface_spec, 0, 0);
    if (gProgram_state.racing) {
        FadePaletteDown();
    } else {
        RunFlic(151);
    }
}

// IDA: void __cdecl GetGraphicsOptions()
// FUNCTION: CARM95 0x0049b87f
void GetGraphicsOptions(void) {
    int value;
    br_scalar br_value;

    value = GetCarSimplificationLevel();
    if (value < 2) {
        gRadio_bastards__options[0].current_value = value;
    } else {
        gRadio_bastards__options[0].current_value = value - 1;
    }

    switch (GetCarTexturingLevel()) {
    case eCTL_none:
        gRadio_bastards__options[1].current_value = 2;
        break;
    case eCTL_transparent:
        gRadio_bastards__options[1].current_value = 1;
        break;
    case eCTL_full:
        gRadio_bastards__options[1].current_value = 0;
        break;

        DETHRACE_DEFAULT_BREAK;
    }

    switch (GetShadowLevel()) {
    case eShadow_none:
        gRadio_bastards__options[2].current_value = 2;
        break;
    case eShadow_us_only:
        gRadio_bastards__options[2].current_value = 1;
        break;
    default:
        gRadio_bastards__options[2].current_value = 0;
        break;
    }

    switch (GetWallTexturingLevel()) {
    case eWTL_none:
        gRadio_bastards__options[3].current_value = 2;
        break;
    case eWTL_linear:
        gRadio_bastards__options[3].current_value = 1;
        break;
    case eWTL_full:
        gRadio_bastards__options[3].current_value = 0;
        break;

        DETHRACE_DEFAULT_BREAK;
    }

    switch (GetRoadTexturingLevel()) {
    case eRTL_none:
        gRadio_bastards__options[4].current_value = 2;
        break;
    case eRTL_full:
        gRadio_bastards__options[4].current_value = 0;
        break;

        DETHRACE_DEFAULT_BREAK;
    }

    br_value = GetYon();
    gRadio_bastards__options[5].current_value = (int)((35.f - br_value) / 5.f);
    if (gRadio_bastards__options[5].current_value > 3) {
        gRadio_bastards__options[5].current_value = 3;
    }

    br_value = GetYonFactor();
    if (br_value >= 1.f) {
        gRadio_bastards__options[6].current_value = 0;
    } else if (br_value >= .5f) {
        gRadio_bastards__options[6].current_value = 1;
    } else if (br_value >= .25f) {
        gRadio_bastards__options[6].current_value = 2;
    } else {
        gRadio_bastards__options[6].current_value = 3;
    }

    if (GetSkyTextureOn()) {
        gRadio_bastards__options[7].current_value = 0;
    } else {
        gRadio_bastards__options[7].current_value = 1;
    }

    if (GetDepthCueingOn()) {
        gRadio_bastards__options[8].current_value = 0;
    } else {
        gRadio_bastards__options[8].current_value = 1;
    }

    if (GetAccessoryRendering()) {
        gRadio_bastards__options[9].current_value = 0;
    } else {
        gRadio_bastards__options[9].current_value = 1;
    }

    if (GetSmokeOn()) {
        gRadio_bastards__options[10].current_value = 0;
    } else {
        gRadio_bastards__options[10].current_value = 1;
    }

    value = GetSoundDetailLevel();
    gRadio_bastards__options[11].current_value = 2 - value;
}

// IDA: void __cdecl SetGraphicsOptions()
// FUNCTION: CARM95 0x0049bb74
void SetGraphicsOptions(void) {

    if (gRadio_bastards__options[0].current_value >= 2) {
        SetCarSimplificationLevel(gRadio_bastards__options[0].current_value + 1);
    } else {
        SetCarSimplificationLevel(gRadio_bastards__options[0].current_value);
    }

    switch (gRadio_bastards__options[1].current_value) {
    case 2:
        SetCarTexturingLevel(eCTL_none);
        break;
    case 1:
        SetCarTexturingLevel(eCTL_transparent);
        break;
    case 0:
        SetCarTexturingLevel(eCTL_full);
        break;
    }

    switch (gRadio_bastards__options[2].current_value) {
    case 0:
        SetShadowLevel(eShadow_everyone);
        break;
    case 1:
        SetShadowLevel(eShadow_us_only);
        break;
    case 2:
        SetShadowLevel(eShadow_none);
        break;
    }

    switch (gRadio_bastards__options[3].current_value) {
    case 0:
        SetWallTexturingLevel(eWTL_full);
        break;
    case 1:
        SetWallTexturingLevel(eWTL_linear);
        break;
    case 2:
        SetWallTexturingLevel(eWTL_none);
        break;
    }

    switch (gRadio_bastards__options[4].current_value) {
    case 0:
        SetRoadTexturingLevel(eRTL_full);
        break;
    case 2:
        SetRoadTexturingLevel(eRTL_none);
        break;
    }

    SetYon(35.f - gRadio_bastards__options[5].current_value * 5.f);

    switch (gRadio_bastards__options[6].current_value) {
    case 0:
        SetYonFactor(1.f);
        break;
    case 1:
        SetYonFactor(.5f);
        break;
    case 2:
        SetYonFactor(.25f);
        break;
    case 3:
        SetYonFactor(.125f);
        break;
    }

    SetSkyTextureOn(1 - gRadio_bastards__options[7].current_value);
    SetDepthCueingOn(1 - gRadio_bastards__options[8].current_value);
    SetAccessoryRendering(1 - gRadio_bastards__options[9].current_value);
    SetSmokeOn(1 - gRadio_bastards__options[10].current_value);
    SetSoundDetailLevel(2 - gRadio_bastards__options[11].current_value);
    SaveOptions();
}

// IDA: void __usercall PlayRadioOn2(int pIndex@<EAX>, int pValue@<EDX>)
// FUNCTION: CARM95 0x00499efe
void PlayRadioOn2(int pIndex, int pValue) {

    RunFlicAt(288,
        gRadio_bastards__options[pIndex].left[DR_FF(pValue)],
        gRadio_bastards__options[pIndex].top);
}

// IDA: void __usercall PlayRadioOff2(int pIndex@<EAX>, int pValue@<EDX>)
// FUNCTION: CARM95 0x0049a05d
void PlayRadioOff2(int pIndex, int pValue) {

    RunFlicAt(287,
        gRadio_bastards__options[pIndex].left[pValue],
        gRadio_bastards__options[pIndex].top);
}

// IDA: void __usercall PlayRadioOn(int pIndex@<EAX>, int pValue@<EDX>)
// FUNCTION: CARM95 0x00499feb
void PlayRadioOn__options(int pIndex, int pValue) {

    RemoveTransientBitmaps(1);
    DontLetFlicFuckWithPalettes();
    TurnFlicTransparencyOn();
    PlayRadioOn2(pIndex, pValue);
    TurnFlicTransparencyOff();
    LetFlicFuckWithPalettes();
}

// IDA: void __usercall PlayRadioOff(int pIndex@<EAX>, int pValue@<EDX>)
// FUNCTION: CARM95 0x0049a024
void PlayRadioOff__options(int pIndex, int pValue) {

    RemoveTransientBitmaps(1);
    DontLetFlicFuckWithPalettes();
    TurnFlicTransparencyOn();
    PlayRadioOff2(pIndex, pValue);
    TurnFlicTransparencyOff();
    LetFlicFuckWithPalettes();
}

// IDA: void __cdecl DrawInitialRadios()
// FUNCTION: CARM95 0x00499e9b
void DrawInitialRadios(void) {
    int i;

    RemoveTransientBitmaps(1);
    DontLetFlicFuckWithPalettes();
    TurnFlicTransparencyOn();
    // FIXME: count of radio buttons does not agree with windows version
    for (i = 0; i < COUNT_OF(gRadio_bastards__options) - 1; i++) {
        PlayRadioOn2(i, gRadio_bastards__options[i].current_value);
    }
    TurnFlicTransparencyOff();
    LetFlicFuckWithPalettes();
}

// IDA: void __usercall RadioChanged(int pIndex@<EAX>, int pNew_value@<EDX>)
// FUNCTION: CARM95 0x00499fa8
void RadioChanged(int pIndex, int pNew_value) {

    PlayRadioOff__options(pIndex, gRadio_bastards__options[pIndex].current_value);
    PlayRadioOn__options(pIndex, pNew_value);
    gRadio_bastards__options[pIndex].current_value = pNew_value;
}

// IDA: int __usercall GraphOptLeft@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x00499f34
int GraphOptLeft(int* pCurrent_choice, int* pCurrent_mode) {
    int new_value;

    DRS3StartSound(gEffects_outlet, 3000);
    new_value = gRadio_bastards__options[*pCurrent_choice - 2].current_value - 1;
    if (new_value < 0) {
        new_value = gRadio_bastards__options[*pCurrent_choice - 2].count - 1;
    }
    RadioChanged(*pCurrent_choice - 2, new_value);
    return 1;
}

// IDA: int __usercall GraphOptRight@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049a093
int GraphOptRight(int* pCurrent_choice, int* pCurrent_mode) {
    int new_value;

    DRS3StartSound(gEffects_outlet, 3000);
    new_value = gRadio_bastards__options[*pCurrent_choice + -2].current_value + 1;
    if (new_value == gRadio_bastards__options[*pCurrent_choice - 2].count) {
        new_value = 0;
    }
    RadioChanged(*pCurrent_choice - 2, new_value);
    return 1;
}

// IDA: int __usercall GraphOptUp@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049a109
int GraphOptUp(int* pCurrent_choice, int* pCurrent_mode) {

    if (*pCurrent_mode == 0) {
        *pCurrent_mode = 1;
        *pCurrent_choice = 13;
        DRS3StartSound(gEffects_outlet, 3000);
        return 1;
    } else if (*pCurrent_choice == 1) {
        *pCurrent_mode = 0;
        *pCurrent_choice = 0;
        DRS3StartSound(gEffects_outlet, 3000);
        return 1;
    } else {
        return 0;
    }
}

// IDA: int __usercall GraphOptDown@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049a19b
int GraphOptDown(int* pCurrent_choice, int* pCurrent_mode) {

    if (*pCurrent_mode == 0) {
        *pCurrent_mode = 1;
        *pCurrent_choice = 2;
        DRS3StartSound(gEffects_outlet, 3000);
        return 1;
    } else if (*pCurrent_choice == 14) {
        *pCurrent_mode = 0;
        *pCurrent_choice = 0;
        DRS3StartSound(gEffects_outlet, 3000);
        return 1;
    } else {
        return 0;
    }
}

// IDA: int __usercall RadioClick@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>, int pX_offset@<EBX>, int pY_offset@<ECX>)
// FUNCTION: CARM95 0x0049a22d
int RadioClick(int* pCurrent_choice, int* pCurrent_mode, int pX_offset, int pY_offset) {
    int i;

    for (i = gRadio_bastards__options[*pCurrent_choice - 2].count - 1; i >= 0; i--) {
        if (gThe_interface_spec__options->mouse_areas[2].left[DR_FF(gGraf_data_index)] + pX_offset + 3 >= gRadio_bastards__options[*pCurrent_choice - 2].left[i]) {
            DRS3StartSound(gEffects_outlet, 3000);
            RadioChanged(*pCurrent_choice - 2, i);
            break;
        }
    }
    return 0;
}

// IDA: int __usercall GraphOptGoAhead@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049a2d1
int GraphOptGoAhead(int* pCurrent_choice, int* pCurrent_mode) {

    GraphOptRight(pCurrent_choice, pCurrent_mode);
    return 0;
}

// IDA: void __usercall PlotAGraphBox(int pIndex@<EAX>, int pColour_value@<EDX>)
//  Suffix added to avoid duplicate symbol
// FUNCTION: CARM95 0x0049a34d
void PlotAGraphBox__options(int pIndex, int pColour_value) {

    if (pIndex >= 0) {
        DrawRRectangle(gBack_screen,
            gThe_interface_spec__options->mouse_areas[2].left[DR_FF(gGraf_data_index)] - 6,
            gRadio_bastards__options[pIndex].top - 3,
            gThe_interface_spec__options->mouse_areas[2].right[DR_FF(gGraf_data_index)] + 3,
            gRadio_bastards__options[pIndex].top + gFonts[kFont_GRYLIT].height + 2 - (TranslationMode() ? 2 : 0), pColour_value);
    }
}

// IDA: void __usercall DrawAGraphBox(int pIndex@<EAX>)
//  Suffix added to avoid duplicate symbol
// FUNCTION: CARM95 0x0049a334
void DrawAGraphBox__options(int pIndex) {

    PlotAGraphBox__options(pIndex, 45);
}

// IDA: void __usercall EraseAGraphBox(int pIndex@<EAX>)
//  Suffix added to avoid duplicate symbol
// FUNCTION: CARM95 0x0049a3e1
void EraseAGraphBox__options(int pIndex) {

    PlotAGraphBox__options(pIndex, 0);
}

// IDA: void __usercall DrawGraphBox(int pCurrent_choice@<EAX>, int pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049a2f3
void DrawGraphBox(int pCurrent_choice, int pCurrent_mode) {

    if (pCurrent_choice != gLast_graph_sel__options) {
        EraseAGraphBox__options(gLast_graph_sel__options - 2);
        DrawAGraphBox__options(pCurrent_choice - 2);
        gLast_graph_sel__options = pCurrent_choice;
    }
}

// IDA: void __cdecl DoGraphicsOptions()
// FUNCTION: CARM95 0x0049b805
void DoGraphicsOptions(void) {
    // GLOBAL: CARM95 0x00519f40
    static tFlicette flicker_on[14] = {
        { 43, { 45, 90 }, { 166, 398 } },
        { 43, { 220, 440 }, { 166, 398 } },
        { 238, { 49, 98 }, { 36, 86 } },
        { 239, { 49, 98 }, { 45, 108 } },
        { 240, { 49, 98 }, { 54, 130 } },
        { 241, { 49, 98 }, { 67, 161 } },
        { 242, { 49, 98 }, { 76, 182 } },
        { 243, { 49, 98 }, { 89, 214 } },
        { 244, { 49, 98 }, { 98, 235 } },
        { 245, { 49, 98 }, { 111, 266 } },
        { 246, { 49, 98 }, { 120, 288 } },
        { 247, { 49, 98 }, { 129, 310 } },
        { 248, { 49, 98 }, { 138, 331 } },
        { 249, { 49, 98 }, { 150, 360 } },
    };
    // GLOBAL: CARM95 0x0051a058
    static tFlicette flicker_off[14] = {
        { 42, { 45, 90 }, { 166, 398 } },
        { 42, { 220, 440 }, { 166, 398 } },
        { 265, { 49, 98 }, { 36, 86 } },
        { 266, { 49, 98 }, { 45, 108 } },
        { 267, { 49, 98 }, { 54, 130 } },
        { 268, { 49, 98 }, { 67, 161 } },
        { 269, { 49, 98 }, { 76, 182 } },
        { 270, { 49, 98 }, { 89, 214 } },
        { 271, { 49, 98 }, { 98, 235 } },
        { 272, { 49, 98 }, { 111, 266 } },
        { 273, { 49, 98 }, { 120, 288 } },
        { 274, { 49, 98 }, { 129, 310 } },
        { 275, { 49, 98 }, { 138, 331 } },
        { 276, { 49, 98 }, { 150, 360 } },
    };
    // GLOBAL: CARM95 0x0051a170
    static tFlicette push[14] = {
        { 154, { 45, 90 }, { 166, 398 } },
        { 45, { 220, 440 }, { 166, 398 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
        { 45, { 210, 440 }, { 170, 408 } },
    };
    // GLOBAL: CARM95 0x0051a288
    static tMouse_area mouse_areas[14] = {
        { { 45, 90 }, { 165, 396 }, { 107, 214 }, { 185, 444 }, 0, 0, 0, NULL },
        { { 220, 440 }, { 165, 396 }, { 276, 552 }, { 185, 444 }, 1, 0, 0, NULL },
        { { 49, 98 }, { 35, 84 }, { 284, 568 }, { 43, 103 }, 2, 1, 0, RadioClick },
        { { 49, 98 }, { 44, 106 }, { 284, 568 }, { 52, 125 }, 3, 1, 0, RadioClick },
        { { 49, 98 }, { 53, 127 }, { 284, 568 }, { 61, 146 }, 4, 1, 0, RadioClick },
        { { 49, 98 }, { 66, 158 }, { 284, 568 }, { 74, 178 }, 5, 1, 0, RadioClick },
        { { 49, 98 }, { 75, 180 }, { 284, 568 }, { 83, 199 }, 6, 1, 0, RadioClick },
        { { 49, 98 }, { 88, 192 }, { 284, 568 }, { 96, 230 }, 7, 1, 0, RadioClick },
        { { 49, 98 }, { 97, 233 }, { 284, 568 }, { 105, 252 }, 8, 1, 0, RadioClick },
        { { 49, 98 }, { 110, 264 }, { 284, 568 }, { 118, 283 }, 9, 1, 0, RadioClick },
        { { 49, 98 }, { 119, 286 }, { 284, 568 }, { 127, 305 }, 10, 1, 0, RadioClick },
        { { 49, 98 }, { 128, 307 }, { 284, 322 }, { 136, 326 }, 11, 1, 0, RadioClick },
        { { 49, 98 }, { 137, 329 }, { 284, 322 }, { 145, 348 }, 12, 1, 0, RadioClick },
        { { 49, 98 }, { 149, 358 }, { 284, 322 }, { 157, 377 }, 13, 1, 0, RadioClick },
    };
    // GLOBAL: CARM95 0x0051a528
    static tInterface_spec interface_spec = {
        0,
        160,
        0,
        0,
        0,
        0,
        1,
        { -1, 0 },
        { -1, 0 },
        { 0, 2 },
        { 1, 13 },
        { NULL, GraphOptLeft },
        { -1, 0 },
        { 1, 0 },
        { 0, 2 },
        { 1, 13 },
        { NULL, GraphOptRight },
        { -1, -1 },
        { 0, -1 },
        { 0, 1 },
        { 0, 13 },
        { GraphOptUp, GraphOptUp },
        { -1, -1 },
        { 1, 1 },
        { 0, 2 },
        { 0, 14 },
        { GraphOptDown, GraphOptDown },
        { 1, 1 },
        { NULL, GraphOptGoAhead },
        { 1, 1 },
        { NULL, NULL },
        NULL,
        DrawGraphBox,
        0,
        NULL,
        DrawInitialRadios,
        NULL,
        0,
        { 0, 0 },
        NULL,
        1,
        1,
        COUNT_OF(flicker_on),
        flicker_on,
        flicker_off,
        push,
        COUNT_OF(mouse_areas),
        mouse_areas,
        0,
        NULL,
    };

    gThe_interface_spec__options = &interface_spec;
    gLast_graph_sel__options = -1;
    LoadFont(kFont_GRYLIT);
    GetGraphicsOptions();
    if (DoInterfaceScreen(&interface_spec, 0, 0) == 0) {
        SetGraphicsOptions();
    }
    if (gProgram_state.racing) {
        FadePaletteDown();
    } else {
        RunFlic(161);
    }
    DisposeFont(12);
}

static int gWheel_menu_values[kWheelSettingsCount];
static int gWheel_menu_save_failed;
static tWheel_bindings gWheel_menu_bindings;
static tWheel_button_binding gWheel_menu_buttons[kWheelButtonCount];
static int gWheel_bindings_dirty;

enum { kWheel_menu_axes = kWheelSettingsCount, kWheel_menu_buttons, kWheel_menu_save, kWheel_menu_cancel };

static void DrawWheelSettings(int choice, int mode) {
    int scale = gGraf_data_index == 0 ? 1 : 2;
    int width = gBack_screen->width;
    int i;
    int y;
    int axes[eWheel_control_count];
    unsigned int available = gHarness_platform.GetWheelAxes(axes, NULL);
    char value[80];
    char auxiliary[80] = "";

    BrPixelmapRectangleFill(gBack_screen, 0, 0, width, gBack_screen->height, 0);
    TransDRPixelmapText(gBack_screen, 18 * scale, 12 * scale, &gFonts[kFont_GRNLIT], "Wheel settings", width);
    for (i = 0; i <= kWheel_menu_save; ++i) {
        tDR_font* font = &gFonts[i == choice ? kFont_GRNLIT : kFont_GRYLIT];
        y = (26 + i * 9) * scale;
        if (i == choice) {
            TransDRPixelmapText(gBack_screen, 9 * scale, y, font, ">", width);
        }
        if (i == kWheel_menu_save) {
            TransDRPixelmapText(gBack_screen, 18 * scale, y, font, "Save and return", width);
        } else if (i == kWheel_menu_axes || i == kWheel_menu_buttons) {
            TransDRPixelmapText(gBack_screen, 18 * scale, y, font, i == kWheel_menu_axes ? "Axis bindings..." : "Button bindings...", width);
        } else {
            const tWheel_setting* setting = &gWheel_settings[i];
            snprintf(value, sizeof(value), "%s", setting->label);
            TransDRPixelmapText(gBack_screen, 18 * scale, y, font, value, width);
            if (setting->max == 1) {
                strcpy(value, gWheel_menu_values[i] ? "On" : "Off");
            } else if (strcmp(setting->ini_key, "FFBGainPercent") == 0) {
                snprintf(value, sizeof(value), "%d%%", gWheel_menu_values[i]);
            } else if (strcmp(setting->ini_key, "FFBInterpolationHz") == 0) {
                snprintf(value, sizeof(value), "%d Hz", gWheel_menu_values[i]);
            } else {
                snprintf(value, sizeof(value), "%d", gWheel_menu_values[i]);
            }
            TransDRPixelmapText(gBack_screen, 205 * scale, y, font, value, width);
        }
    }
    if (!harness_game_config.wheel_enabled) {
        strcpy(value, "No active axes - open Axis bindings");
    } else {
        char readings[eWheel_control_count][12];
        for (i = 0; i < eWheel_control_count; ++i) {
            if (available & (1u << i)) {
                int input = axes[i];
                if (i != eWheel_steering && input < 0) {
                    input = 0;
                }
                snprintf(readings[i], sizeof(readings[i]), "%d%%", input * 100 / 65535);
            } else {
                strcpy(readings[i], "--");
            }
        }
        snprintf(value, sizeof(value), "Steer %s    Gas %s    Brake %s",
            readings[eWheel_steering], readings[eWheel_throttle], readings[eWheel_brake]);
        snprintf(auxiliary, sizeof(auxiliary), "Handbrake %s    Clutch %s", readings[eWheel_handbrake], readings[eWheel_clutch]);
    }
    TransDRPixelmapText(gBack_screen, 18 * scale, 153 * scale, &gFonts[kFont_GRYLIT], value, width);
    TransDRPixelmapText(gBack_screen, 18 * scale, 165 * scale, &gFonts[kFont_GRYLIT], auxiliary, width);
    TransDRPixelmapText(gBack_screen, 18 * scale, 182 * scale, &gFonts[kFont_GRYLIT],
        gWheel_menu_save_failed ? "Could not save wheel-settings.ini" : "Arrows: edit    Enter: select    Esc: cancel", width);
}

static int ChangeWheelSetting(int choice, int direction) {
    if (choice >= 0 && choice < kWheelSettingsCount) {
        const tWheel_setting* setting = &gWheel_settings[choice];
        int value = gWheel_menu_values[choice] + direction * setting->step;
        if (value < setting->min) {
            value = setting->min;
        } else if (value > setting->max) {
            value = setting->max;
        }
        if (value != gWheel_menu_values[choice]) {
            gWheel_menu_values[choice] = value;
            DRS3StartSound(gEffects_outlet, 3000);
            gWheel_menu_save_failed = 0;
        }
    }
    return 0;
}

static int WheelSettingLeft(int* choice, int* mode) {
    return ChangeWheelSetting(*choice, -1);
}

static int WheelSettingRight(int* choice, int* mode) {
    return ChangeWheelSetting(*choice, 1);
}

static int ConfirmWheelSettings(int* choice, int* mode) {
    int previous_settings[kWheelSettingsCount];
    if (*choice == kWheel_menu_axes || *choice == kWheel_menu_buttons) {
        return 1;
    }
    if (*choice != kWheel_menu_save) {
        return 0;
    }
    Harness_GetWheelSettings(previous_settings);
    gWheel_menu_save_failed = !Harness_SaveWheelSettings(gWheel_menu_values, &gWheel_menu_bindings, gWheel_menu_buttons);
    if (!gWheel_menu_save_failed && (gWheel_bindings_dirty || memcmp(previous_settings, gWheel_menu_values, sizeof(previous_settings)) != 0)) {
        gHarness_platform.ReloadWheelInputs();
    }
    return !gWheel_menu_save_failed;
}

static void StartWheelSettings(void) {
    DrawWheelSettings(0, 0);
    PDScreenBufferSwap(0);
    EnsurePaletteUp();
}

static int gWheel_capture_control;
static tU32 gWheel_capture_start;
static char* gWheel_capture_status;

static const char* WheelBindingDevice(int control) {
    const char* device = gWheel_menu_bindings.axes[control].device;
    if (*device == '\0') {
        device = gWheel_menu_bindings.axes[eWheel_steering].device;
    }
    return *device == '\0' ? "legacy:dfgt" : device;
}

static void FinishWheelCapture(char* message) {
    gHarness_platform.EndWheelCapture();
    gWheel_capture_control = -1;
    gWheel_capture_status = message;
}

static void UpdateWheelCapture(void) {
    tWheel_axis_capture capture;
    int target = gWheel_capture_control;
    int result;
    int i;
    if (target < 0) {
        return;
    }
    if (PDGetTotalTime() - gWheel_capture_start >= 10000) {
        FinishWheelCapture("No movement detected - try again");
        return;
    }
    result = gHarness_platform.PollWheelAxisCapture(&capture);
    if (result == -2) {
        FinishWheelCapture("Device order changed - restart and try again");
    } else if (result < 0) {
        FinishWheelCapture("Capture interrupted - try again");
    } else if (result > 0) {
        if (target == eWheel_steering && (capture.rest < -24576 || capture.rest > 24576)) {
            FinishWheelCapture("Center the wheel before starting capture");
            return;
        }
        for (i = 0; i < eWheel_control_count; ++i) {
            const char* device = WheelBindingDevice(i);
            if (i != target && gWheel_menu_bindings.axes[i].axis == capture.axis
                && (strcmp(device, capture.device) == 0
                    || (strcmp(device, "legacy:dfgt") == 0 && strstr(capture.device, "Driving Force GT") != NULL))) {
                FinishWheelCapture("Axis already assigned - clear the old bind first");
                return;
            }
        }
        if (target == eWheel_steering) {
            // Editing the steering device must not silently move a pedal that inherited its device.
            for (i = eWheel_throttle; i < eWheel_control_count; ++i) {
                tWheel_axis_config* pedal = &gWheel_menu_bindings.axes[i];
                if (pedal->axis >= 0 && pedal->device[0] == '\0') {
                    snprintf(pedal->device, sizeof(pedal->device), "%s", WheelBindingDevice(i));
                    gWheel_menu_bindings.overrides |= 1u << i;
                }
            }
        }
        Wheel_AssignCapturedAxis(&gWheel_menu_bindings, (tWheel_control)target, &capture);
        gWheel_bindings_dirty = 1;
        FinishWheelCapture("Axis assigned - save on the Wheel Settings page");
    }
}

static void DrawSteeringCenter(int scale, int width) {
    const tWheel_axis_config* pending = &gWheel_menu_bindings.axes[eWheel_steering];
    const tWheel_axis_config* applied = &harness_game_config.wheel_axes[eWheel_steering];
    int values[eWheel_control_count];
    int raw;
    char text[80];

    if (pending->axis != applied->axis || strcmp(pending->device, applied->device) != 0) {
        strcpy(text, "Save the new steering axis to preview it");
    } else if (!(gHarness_platform.GetWheelAxes(values, &raw) & (1u << eWheel_steering))) {
        strcpy(text, "Steering axis not available");
    } else {
        if (PDKeyDown(KEY_HOME)) {
            gWheel_capture_status = Wheel_SetSteeringCenter(&gWheel_menu_bindings, raw)
                ? "Center set - save on the Wheel Settings page" : "Move the wheel closer to center first";
        }
        snprintf(text, sizeof(text), "Raw %d   Center %d   Home: set center", raw, gWheel_menu_bindings.steering_center);
    }
    TransDRPixelmapText(gBack_screen, 18 * scale, 140 * scale, &gFonts[kFont_GRYLIT], text, width);
}

static void DrawWheelAxisBindings(int choice, int mode) {
    static char* labels[eWheel_control_count] = { "Steering", "Throttle", "Brake", "Handbrake", "Clutch" };
    int scale = gGraf_data_index == 0 ? 1 : 2;
    int width = gBack_screen->width;
    int i;
    char detail[80];

    UpdateWheelCapture();
    if (gWheel_capture_control < 0 && choice < eWheel_control_count && PDKeyDown(KEY_DELETE)) {
        if (gWheel_menu_bindings.axes[choice].axis >= 0) {
            gWheel_menu_bindings.axes[choice].axis = -1;
            gWheel_menu_bindings.overrides |= 1u << choice;
            gWheel_bindings_dirty = 1;
            gWheel_capture_status = "Binding cleared - keyboard will be used";
        }
    }
    BrPixelmapRectangleFill(gBack_screen, 0, 0, width, gBack_screen->height, 0);
    TransDRPixelmapText(gBack_screen, 18 * scale, 12 * scale, &gFonts[kFont_GRNLIT], "Axis bindings", width);
    for (i = 0; i <= eWheel_control_count; ++i) {
        tDR_font* font = &gFonts[i == choice ? kFont_GRNLIT : kFont_GRYLIT];
        int y = (27 + i * 20) * scale;
        if (i == choice) {
            TransDRPixelmapText(gBack_screen, 9 * scale, y, font, ">", width);
        }
        if (i == eWheel_control_count) {
            TransDRPixelmapText(gBack_screen, 18 * scale, y, font, "Back to wheel settings", width);
        } else {
            const tWheel_axis_config* axis = &gWheel_menu_bindings.axes[i];
            const char* device = WheelBindingDevice(i);
            TransDRPixelmapText(gBack_screen, 18 * scale, y, font, labels[i], width);
            if (axis->axis < 0) {
                strcpy(detail, "Keyboard (no axis)");
            } else {
                snprintf(detail, sizeof(detail), "%.33s / %d%s", strcmp(device, "legacy:dfgt") == 0 ? "Driving Force GT" : device,
                    axis->axis, axis->invert ? " INV" : "");
            }
            TransDRPixelmapText(gBack_screen, 27 * scale, y + 10 * scale, &gFonts[kFont_GRYLIT], detail, width);
        }
    }
    if (gWheel_capture_control >= 0) {
        char* prompt = "Press the selected pedal";
        if (gWheel_capture_control == eWheel_steering) {
            prompt = "Turn the wheel RIGHT";
        } else if (gWheel_capture_control == eWheel_handbrake) {
            prompt = "Pull the handbrake";
        }
        TransDRPixelmapText(gBack_screen, 18 * scale, 151 * scale, &gFonts[kFont_GRNLIT], prompt, width);
        TransDRPixelmapText(gBack_screen, 18 * scale, 165 * scale, &gFonts[kFont_GRYLIT], "Esc: stop capture", width);
    } else {
        if (choice == eWheel_steering) {
            DrawSteeringCenter(scale, width);
            TransDRPixelmapText(gBack_screen, 18 * scale, 156 * scale, &gFonts[kFont_GRNLIT], gWheel_capture_status, width);
        } else {
            TransDRPixelmapText(gBack_screen, 18 * scale, 144 * scale, &gFonts[kFont_GRNLIT], gWheel_capture_status, width);
            TransDRPixelmapText(gBack_screen, 18 * scale, 157 * scale, &gFonts[kFont_GRYLIT], "Release pedals and handbrake before capture", width);
        }
        TransDRPixelmapText(gBack_screen, 18 * scale, 170 * scale, &gFonts[kFont_GRYLIT], "Enter: bind   Left/Right: invert   Del: clear", width);
        TransDRPixelmapText(gBack_screen, 18 * scale, 183 * scale, &gFonts[kFont_GRYLIT], "Esc: back", width);
    }
}

static int AxisBindingUp(int* choice, int* mode) {
    if (gWheel_capture_control < 0) {
        *choice = *choice == 0 ? eWheel_control_count : *choice - 1;
    }
    return 0;
}

static int AxisBindingDown(int* choice, int* mode) {
    if (gWheel_capture_control < 0) {
        *choice = *choice == eWheel_control_count ? 0 : *choice + 1;
    }
    return 0;
}

static int InvertAxisBinding(int* choice, int* mode) {
    if (gWheel_capture_control < 0 && *choice < eWheel_control_count) {
        tWheel_axis_config* axis = &gWheel_menu_bindings.axes[*choice];
        if (axis->axis >= 0) {
            axis->invert = !axis->invert;
            gWheel_menu_bindings.overrides |= 1u << *choice;
            gWheel_bindings_dirty = 1;
            gWheel_capture_status = "Direction changed";
        }
    }
    return 0;
}

static int ConfirmAxisBinding(int* choice, int* mode) {
    if (gWheel_capture_control >= 0) {
        return 0;
    }
    if (*choice == eWheel_control_count) {
        return 1;
    }
    if (gHarness_platform.BeginWheelAxisCapture()) {
        gWheel_capture_control = *choice;
        gWheel_capture_start = PDGetTotalTime();
    } else {
        gWheel_capture_status = "No joystick axes available - connect a device";
    }
    return 0;
}

static int EscapeAxisBinding(int* choice, int* mode) {
    if (gWheel_capture_control >= 0) {
        FinishWheelCapture("Capture cancelled");
        return 0;
    }
    return 1;
}

static void DoWheelAxisBindings(void) {
    tInterface_spec spec;
    memset(&spec, 0, sizeof(spec));
    spec.move_up_proc[0] = AxisBindingUp;
    spec.move_down_proc[0] = AxisBindingDown;
    spec.move_left_proc[0] = InvertAxisBinding;
    spec.move_right_proc[0] = InvertAxisBinding;
    spec.go_ahead_proc[0] = ConfirmAxisBinding;
    spec.escape_proc[0] = EscapeAxisBinding;
    spec.escape_code = -1;
    spec.draw_proc = DrawWheelAxisBindings;
    spec.dont_save_or_load = 1;
    gWheel_capture_control = -1;
    gWheel_capture_status = "";
    DoInterfaceScreen(&spec, 0, 0);
    gHarness_platform.EndWheelCapture();
}

static void UpdateWheelButtonCapture(void) {
    tWheel_button_binding capture;
    int target = gWheel_capture_control;
    int result;
    int i;
    if (target < 0) {
        return;
    }
    if (PDGetTotalTime() - gWheel_capture_start >= 10000) {
        FinishWheelCapture("No button pressed - try again");
        return;
    }
    result = gHarness_platform.PollWheelButtonCapture(&capture);
    if (result == -2) {
        FinishWheelCapture("Device order changed - restart and try again");
    } else if (result < 0) {
        FinishWheelCapture("Capture interrupted - try again");
    } else if (result > 0) {
        for (i = 0; i < kWheelButtonCount; ++i) {
            const tWheel_button_binding* binding = &gWheel_menu_buttons[i];
            if (i != target && binding->index == capture.index && binding->hat_mask == capture.hat_mask
                && strcmp(binding->device, capture.device) == 0) {
                FinishWheelCapture("Already assigned - clear the old bind first");
                return;
            }
        }
        gWheel_menu_buttons[target] = capture;
        gWheel_bindings_dirty = 1;
        FinishWheelCapture("Button assigned - save on the Wheel Settings page");
    }
}

static void DrawWheelButtonBindings(int choice, int mode) {
    static const char* const hat_names[9] = { "", "Up", "Right", "", "Down", "", "", "", "Left" };
    enum { visible = 7 };
    int scale = gGraf_data_index == 0 ? 1 : 2;
    int width = gBack_screen->width;
    int first = (choice / visible) * visible;
    int i;
    char detail[80];

    UpdateWheelButtonCapture();
    if (gWheel_capture_control < 0 && PDKeyDown(KEY_DELETE) && gWheel_menu_buttons[choice].index >= 0) {
        gWheel_menu_buttons[choice].index = -1;
        gWheel_bindings_dirty = 1;
        gWheel_capture_status = "Binding cleared";
    }
    BrPixelmapRectangleFill(gBack_screen, 0, 0, width, gBack_screen->height, 0);
    snprintf(detail, sizeof(detail), "Button bindings    %d / %d", first / visible + 1, (kWheelButtonCount + visible - 1) / visible);
    TransDRPixelmapText(gBack_screen, 18 * scale, 10 * scale, &gFonts[kFont_GRNLIT], detail, width);
    for (i = first; i < first + visible && i < kWheelButtonCount; ++i) {
        tDR_font* font = &gFonts[i == choice ? kFont_GRNLIT : kFont_GRYLIT];
        const tWheel_button_binding* binding = &gWheel_menu_buttons[i];
        int y = (24 + (i - first) * 17) * scale;
        if (i == choice) {
            TransDRPixelmapText(gBack_screen, 9 * scale, y, font, ">", width);
        }
        snprintf(detail, sizeof(detail), "%s", gWheel_button_actions[i].label);
        TransDRPixelmapText(gBack_screen, 18 * scale, y, font, detail, width);
        if (binding->index < 0) {
            strcpy(detail, "Not assigned");
        } else if (binding->hat_mask != 0) {
            snprintf(detail, sizeof(detail), "%.28s / POV %d %s", binding->device, binding->index, hat_names[binding->hat_mask]);
        } else {
            snprintf(detail, sizeof(detail), "%.32s / Button %d", binding->device, binding->index);
        }
        TransDRPixelmapText(gBack_screen, 27 * scale, y + 8 * scale, &gFonts[kFont_GRYLIT], detail, width);
    }
    if (gWheel_capture_control >= 0) {
        TransDRPixelmapText(gBack_screen, 18 * scale, 153 * scale, &gFonts[kFont_GRNLIT], "Press a button or move the D-pad", width);
        TransDRPixelmapText(gBack_screen, 18 * scale, 168 * scale, &gFonts[kFont_GRYLIT], "Esc: stop capture", width);
    } else {
        TransDRPixelmapText(gBack_screen, 18 * scale, 148 * scale, &gFonts[kFont_GRNLIT], gWheel_capture_status, width);
        TransDRPixelmapText(gBack_screen, 18 * scale, 165 * scale, &gFonts[kFont_GRYLIT], "Enter: bind    Del: clear    Esc: back", width);
        TransDRPixelmapText(gBack_screen, 18 * scale, 179 * scale, &gFonts[kFont_GRYLIT], "Up/Down: select    Left/Right: skip 7", width);
    }
}

static int MoveWheelButtonChoice(int* choice, int delta) {
    if (gWheel_capture_control < 0) {
        *choice = (*choice + delta + kWheelButtonCount) % kWheelButtonCount;
    }
    return 0;
}

static int WheelButtonUp(int* choice, int* mode) {
    return MoveWheelButtonChoice(choice, -1);
}

static int WheelButtonDown(int* choice, int* mode) {
    return MoveWheelButtonChoice(choice, 1);
}

static int WheelButtonLeft(int* choice, int* mode) {
    return MoveWheelButtonChoice(choice, -7);
}

static int WheelButtonRight(int* choice, int* mode) {
    return MoveWheelButtonChoice(choice, 7);
}

static int ConfirmWheelButton(int* choice, int* mode) {
    if (gWheel_capture_control < 0) {
        if (gHarness_platform.BeginWheelButtonCapture()) {
            gWheel_capture_control = *choice;
            gWheel_capture_start = PDGetTotalTime();
        } else {
            gWheel_capture_status = "No joystick buttons available";
        }
    }
    return 0;
}

static void DoWheelButtonBindings(void) {
    tInterface_spec spec;
    memset(&spec, 0, sizeof(spec));
    spec.move_up_proc[0] = WheelButtonUp;
    spec.move_down_proc[0] = WheelButtonDown;
    spec.move_left_proc[0] = WheelButtonLeft;
    spec.move_right_proc[0] = WheelButtonRight;
    spec.go_ahead_proc[0] = ConfirmWheelButton;
    spec.escape_proc[0] = EscapeAxisBinding;
    spec.escape_code = -1;
    spec.draw_proc = DrawWheelButtonBindings;
    spec.dont_save_or_load = 1;
    gWheel_capture_control = -1;
    gWheel_capture_status = "";
    DoInterfaceScreen(&spec, 0, 0);
    gHarness_platform.EndWheelCapture();
}

static void DoWheelSettings(void) {
    tInterface_spec spec;
    int choice = 0;
    int result;
    memset(&spec, 0, sizeof(spec));
    spec.move_left_proc[0] = WheelSettingLeft;
    spec.move_right_proc[0] = WheelSettingRight;
    spec.move_up_delta[0] = -1;
    spec.move_down_delta[0] = 1;
    spec.move_up_max[0] = kWheel_menu_save;
    spec.move_down_max[0] = kWheel_menu_save;
    spec.go_ahead_allowed[0] = 1;
    spec.go_ahead_proc[0] = ConfirmWheelSettings;
    spec.escape_allowed[0] = 1;
    spec.escape_code = kWheel_menu_cancel;
    spec.draw_proc = DrawWheelSettings;
    spec.start_proc2 = StartWheelSettings;
    spec.dont_save_or_load = 1;
    Harness_GetWheelSettings(gWheel_menu_values);
    Harness_GetWheelBindings(&gWheel_menu_bindings);
    memcpy(gWheel_menu_buttons, harness_game_config.wheel_buttons, sizeof(gWheel_menu_buttons));
    gWheel_bindings_dirty = 0;
    gWheel_menu_save_failed = 0;
    for (;;) {
        result = DoInterfaceScreen(&spec, 0, choice);
        if (result == kWheel_menu_axes) {
            DoWheelAxisBindings();
        } else if (result == kWheel_menu_buttons) {
            DoWheelButtonBindings();
        } else {
            break;
        }
        choice = result;
    }
}

// IDA: void __cdecl CalibrateJoysticks()
// FUNCTION: CARM95 0x0049bf81
void CalibrateJoysticks(void) {
#ifdef __DOS__
    tJoy_calib_stage stage;
    int escaped;
    int joy_value_x;
    int joy_value_y;
    int key;
    int top_left[2];
    int bot_right[2];
    int centre[2];
    int range[2];
    int min[2];
    int i;
    int saved_1x;
    int saved_1y;
    int saved_2x;
    int saved_2y;
    int max;
    char s[256];

    NOT_IMPLEMENTED();
#else
    if (gHarness_platform.GetWheelAxes != NULL) {
        DoWheelSettings();
    } else {
        NetFullScreenMessage(kMiscString_USE_SYSTEM_CONTROL_PANEL_FOR_JOYSTICKS, 0);
    }
#endif
}

// IDA: void __usercall StripControls(unsigned char *pStr@<EAX>)
// FUNCTION: CARM95 0x0049c0b4
void StripControls(unsigned char* pStr) {
    int i;
    int len;

    len = strlen((char*)pStr);
    for (i = 0; i < len; i++) {
        if (pStr[i] < ' ') {
#ifdef DETHRACE_FIX_BUGS
            memmove(&pStr[i], &pStr[i] + 1, (len - i) * sizeof(char));
#else
            memcpy(&pStr[i], &pStr[i] + 1, (len - i) * sizeof(char));
#endif
            len--;
#ifdef DETHRACE_FIX_BUGS
            // correctly handle stripping multiple control characters
            i--;
#endif
        }
    }
}

// IDA: void __cdecl LoadKeyNames()
// FUNCTION: CARM95 0x0049bf9b
void LoadKeyNames(void) {
    int i;
    FILE* f;
    tPath_name the_path;
    unsigned char s[256];

    PathCat(the_path, gApplication_path, "KEYNAMES.TXT");
    f = DRfopen(the_path, "rt");
    if (f == NULL) {
        FatalError(kFatalError_OpenKeyNamesFile);
    }
    for (i = 0; i < COUNT_OF(gKey_names); i++) {
        fgets((char*)s, sizeof(s), f);
        StripControls(s);
        gKey_names[i] = BrMemAllocate(strlen((char*)s) + 1, kMem_key_names);
        strcpy(gKey_names[i], (char*)s);
    }
    fclose(f);
}

// IDA: void __cdecl DisposeKeyNames()
// FUNCTION: CARM95 0x0049c133
void DisposeKeyNames(void) {
    int i;

    for (i = 0; i < COUNT_OF(gKey_names); i++) {
        BrMemFree(gKey_names[i]);
    }
}

// IDA: void __cdecl SaveOrigKeyMapping()
// FUNCTION: CARM95 0x0049ab5e
void SaveOrigKeyMapping(void) {

    memcpy(gOrig_key_mapping, gKey_mapping, sizeof(gKey_mapping));
}

// IDA: void __usercall GetKeyCoords(int pIndex@<EAX>, int *pY@<EDX>, int *pName_x@<EBX>, int *pKey_x@<ECX>, int *pEnd_box)
// FUNCTION: CARM95 0x0049a8e2
void GetKeyCoords(int pIndex, int* pY, int* pName_x, int* pKey_x, int* pEnd_box) {
    int col;

    if (pIndex < 0) {
        *pName_x = gCurrent_graf_data->key_assign_col_1;
        *pKey_x = 0;
        *pEnd_box = gCurrent_graf_data->key_assign_col_2 + gCurrent_graf_data->key_assign_col_2 - gCurrent_graf_data->key_assign_col_1 - 7;
        *pY = gCurrent_graf_data->key_assign_key_map_y;
    } else {
        if ((gKey_count + 1) / 2 <= pIndex) {
            col = 1;
        } else {
            col = 0;
        }
        *pY = (pIndex % ((gKey_count + 1) / 2)) * gCurrent_graf_data->key_assign_y_pitch + gCurrent_graf_data->key_assign_y;
        if (col != 0) {
            *pName_x = gCurrent_graf_data->key_assign_col_2;
            *pKey_x = gCurrent_graf_data->key_assign_col_2_a;
            *pEnd_box = gCurrent_graf_data->key_assign_col_2 + gCurrent_graf_data->key_assign_col_2 - gCurrent_graf_data->key_assign_col_1 - 7;
        } else {
            *pName_x = gCurrent_graf_data->key_assign_col_1;
            *pKey_x = gCurrent_graf_data->key_assign_col_1_a;
            *pEnd_box = gCurrent_graf_data->key_assign_col_2 - 7;
        }
    }
}

// IDA: void __cdecl SetKeysToDefault()
// FUNCTION: CARM95 0x0049b3f3
void SetKeysToDefault(void) {
    FILE* f;
    tPath_name the_path;
    int i;

    PathCat(the_path, gApplication_path, "DKEYMAPX.TXT");
    the_path[strlen(the_path) - 5] = '0' + gKey_map_index;
    f = DRfopen(the_path, "rt");
    if (f == NULL) {
        FatalError(kFatalError_OpenKeyMapFile);
    }
    for (i = 0; i < COUNT_OF(gKey_mapping); i++) {
        fscanf(f, "%d", &gKey_mapping[i]);
    }
    fclose(f);
}

// IDA: void __cdecl SaveKeyMapping()
// FUNCTION: CARM95 0x0049ab7a
void SaveKeyMapping(void) {
    FILE* f;
    tPath_name the_path;
    int i;

    PathCat(the_path, gApplication_path, "KEYMAP_X.TXT");
    the_path[strlen(the_path) - 5] = '0' + gKey_map_index;
    PDFileUnlock(the_path);
    f = DRfopen(the_path, "wb");
    if (f == NULL) {
        FatalError(kFatalError_OpenKeyMapFile);
    }
    for (i = 0; i < COUNT_OF(gKey_mapping); i++) {
        fprintf(f, "%d", gKey_mapping[i]);
        fputc('\r', f);
        fputc('\n', f);
    }
    fclose(f);
}

// IDA: void __usercall ChangeKeyMapIndex(int pNew_one@<EAX>)
// FUNCTION: CARM95 0x0049ab3c
void ChangeKeyMapIndex(int pNew_one) {

    SaveKeyMapping();
    gKey_map_index = pNew_one;
    LoadKeyMapping();
    SaveOrigKeyMapping();
}

// IDA: void __usercall DrawKeyAssignments(int pCurrent_choice@<EAX>, int pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049a3fa
void DrawKeyAssignments(int pCurrent_choice, int pCurrent_mode) {
    int i;
    int y;
    int x_coord;
    int y_coord;
    int name_x;
    int key_x;
    int new_key;
    int end_box;
    tDR_font* font_n;
    tDR_font* font_k;
    // GLOBAL: CARM95 0x51a654
    static int on_radios_last_time;

#if defined(DETHRACE_FIX_BUGS)
    font_k = &gFonts[kFont_GRYDK];
#endif
    if (gMouse_in_use && pCurrent_choice == 4) {
        GetMousePosition(&x_coord, &y_coord);
        if (y_coord >= gCurrent_graf_data->key_assign_key_map_y
            && y_coord <= gCurrent_graf_data->key_assign_key_map_y + gFonts[kFont_GRYLIT].height + 5
            && x_coord > gCurrent_graf_data->key_assign_col_1
            && x_coord < gCurrent_graf_data->key_assign_col_2 + gCurrent_graf_data->key_assign_col_2 - gCurrent_graf_data->key_assign_col_1 - 7) {
            gCurrent_key = -1;
        } else {
            if (x_coord > gCurrent_graf_data->key_assign_col_2) {
                new_key = (gKey_count + 1) / 2;
            } else {
                new_key = 0;
            }
            if (y_coord >= gCurrent_graf_data->key_assign_y - 2
                && y_coord < gCurrent_graf_data->key_assign_y + gCurrent_graf_data->key_assign_y_pitch * (gKey_count + 1) / 2) {
                new_key += (y_coord - gCurrent_graf_data->key_assign_y - 2) / gCurrent_graf_data->key_assign_y_pitch;
                if (new_key >= 0 && new_key < gKey_count) {
                    gCurrent_key = new_key;
                }
            }
        }
    }
    BrPixelmapRectangleFill(gBack_screen,
        gCurrent_graf_data->key_assign_col_1 - 3,
        gCurrent_graf_data->key_assign_y - 3,
        2 * (gCurrent_graf_data->key_assign_col_2 - gCurrent_graf_data->key_assign_col_1) - 3,
        gCurrent_graf_data->key_assign_y_pitch * gKey_count / 2 + 4,
        0);
    GetKeyCoords(-1, &y, &name_x, &key_x, &end_box);
    DrawRRectangle(gBack_screen, name_x - 3, y - 3, end_box, gFonts[kFont_GRYLIT].height + y + 2 - (TranslationMode() ? 2 : 0), 0);
    for (i = 0; i < gKey_count; i++) {
        GetKeyCoords(i, &y, &name_x, &key_x, &end_box);
        if (i == gCurrent_key && pCurrent_mode != 0) {
            font_n = &gFonts[kFont_GRNLIT];
            font_k = &gFonts[kFont_GRYLIT];
        } else {
            font_n = &gFonts[kFont_GRNDK];
            font_k = &gFonts[kFont_GRYDK];
        }
        TransDRPixelmapText(gBack_screen, name_x, y, font_n, GetMiscString(kMiscString_InputOptions_START + i), 640);
        TransDRPixelmapText(gBack_screen, key_x, y, font_k, gKey_names[gKey_mapping[gKey_defns[i]] + 2], 640);
        if (i == gCurrent_key && pCurrent_mode != 0) {
            DrawRRectangle(gBack_screen, name_x - 3, y - 3, end_box, font_k->height + y + 2 - (TranslationMode() ? 2 : 0), 45);
        }
    }
    if (gCurrent_key < 0 && pCurrent_mode != 0) {
        GetKeyCoords(-1, &y, &name_x, &key_x, &end_box);
        DrawRRectangle(gBack_screen, name_x - 3, y - 3, end_box, font_k->height + y + 2 - (TranslationMode() ? 2 : 0), 45);
    }
    if (on_radios_last_time && (pCurrent_mode == 0 || gCurrent_key >= 0)) {
        DontLetFlicFuckWithPalettes();
        TurnFlicTransparencyOn();
        RunFlicAt(193, gCurrent_graf_data->key_assign_flic_x, gCurrent_graf_data->key_assign_flic_y);
        TurnFlicTransparencyOff();
        LetFlicFuckWithPalettes();
    } else if (!on_radios_last_time && pCurrent_mode != 0 && gCurrent_key < 0) {
        DontLetFlicFuckWithPalettes();
        TurnFlicTransparencyOn();
        RunFlicAt(194, gCurrent_graf_data->key_assign_flic_x, gCurrent_graf_data->key_assign_flic_y);
        TurnFlicTransparencyOff();
        LetFlicFuckWithPalettes();
    }
    on_radios_last_time = pCurrent_mode != 0 && gCurrent_key < 0;
}

// IDA: int __usercall KeyAssignLeft@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049aa3a
int KeyAssignLeft(int* pCurrent_choice, int* pCurrent_mode) {
    int new_index;

    if (gCurrent_key < 0) {
        if (gKey_map_index == 0) {
            new_index = 3;
        } else {
            new_index = gKey_map_index - 1;
        }
        ChangeKeyMapIndex(new_index);
        RadioChanged(12, new_index);
        DRS3StartSound(gEffects_outlet, 3000);
        return 1;
    } else {
        if (gCurrent_key >= (gKey_count + 1) / 2) {
            gCurrent_key -= (gKey_count + 1) / 2;
        } else {
            gCurrent_key += (gKey_count + 1) / 2;
            if (gCurrent_key >= gKey_count) {
                gCurrent_key -= (gKey_count + 1) / 2;
            }
        }
        DRS3StartSound(gEffects_outlet, 3000);
        return 1;
    }
}

// IDA: int __usercall KeyAssignRight@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049ac6f
int KeyAssignRight(int* pCurrent_choice, int* pCurrent_mode) {
    int new_index;

    if (gCurrent_key < 0) {
        if (gKey_map_index >= 3) {
            new_index = 0;
        } else {
            new_index = gKey_map_index + 1;
        }
        ChangeKeyMapIndex(new_index);
        RadioChanged(12, new_index);
        DRS3StartSound(gEffects_outlet, 3000);
        return 1;
    } else {
        if (gCurrent_key >= (gKey_count + 1) / 2) {
            gCurrent_key -= (gKey_count + 1) / 2;
        } else {
            gCurrent_key += (gKey_count + 1) / 2;
            if (gCurrent_key >= gKey_count) {
                gCurrent_key -= (gKey_count + 1) / 2;
            }
        }
        DRS3StartSound(gEffects_outlet, 3000);
        return 1;
    }
}

// IDA: int __usercall KeyAssignUp@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049ad71
int KeyAssignUp(int* pCurrent_choice, int* pCurrent_mode) {

    if (*pCurrent_mode == 0) {
        gCurrent_key = -1;
        *pCurrent_choice = 4;
        *pCurrent_mode = 1;
        DRS3StartSound(gEffects_outlet, 3000);
    } else if (gCurrent_key < 0) {
        gCurrent_key = (gKey_count + 1) / 2 - 1;
        *pCurrent_choice = 4;
        *pCurrent_mode = 1;
        DRS3StartSound(gEffects_outlet, 3000);
    } else if (gCurrent_key > (gKey_count + 1) / 2) {
        gCurrent_key -= 1;
    } else if (gCurrent_key == (gKey_count + 1) / 2) {
        *pCurrent_choice = 0;
        *pCurrent_mode = 0;
    } else if (gCurrent_key != 0) {
        gCurrent_key -= 1;
    } else {
        *pCurrent_choice = 0;
        *pCurrent_mode = 0;
    }
    DRS3StartSound(gEffects_outlet, 3000);
    return 1;
}

// IDA: int __usercall KeyAssignDown@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049ae9b
int KeyAssignDown(int* pCurrent_choice, int* pCurrent_mode) {

    if (*pCurrent_mode == 0) {
        if (*pCurrent_choice < 2) {
            gCurrent_key = 0;
        } else {
            gCurrent_key = (gKey_count + 1) / 2;
        }
        *pCurrent_choice = 4;
        *pCurrent_mode = 1;
    } else if (gCurrent_key < 0) {
        *pCurrent_choice = 0;
        *pCurrent_mode = 0;
    } else {
        if ((gKey_count + 1) / 2 <= gCurrent_key) {
            if (gCurrent_key < gKey_count - 1) {
                gCurrent_key += 1;
            } else {
                gCurrent_key = -1;
            }
        } else if (gCurrent_key < ((gKey_count + 1) / 2 - 1)) {
            gCurrent_key += 1;
        } else {
            gCurrent_key = -1;
        }
    }
    DRS3StartSound(gEffects_outlet, 3000);
    return 1;
}

// IDA: int __usercall KeyAssignGoAhead@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>)
// FUNCTION: CARM95 0x0049afa5
int KeyAssignGoAhead(int* pCurrent_choice, int* pCurrent_mode) {
    int key;
    int i;
    int j;
    int y;
    int new_index;
    int disallowed;
    int name_x;
    int key_x;
    int end_box;
    tDR_font* font;

    RemoveTransientBitmaps(1);
    if (*pCurrent_mode != 0) {
        if (gCurrent_key < 0) {
            if (gKey_map_index >= 3) {
                new_index = 0;
            } else {
                new_index = gKey_map_index + 1;
            }
            ChangeKeyMapIndex(new_index);
            RadioChanged(12, new_index);
        } else {
            font = &gFonts[kFont_GRYLIT];
            PDScreenBufferSwap(0);
            CyclePollKeys();
            PollKeys();
            WaitForNoKeys();
            GetKeyCoords(gCurrent_key, &y, &name_x, &key_x, &end_box);
            font = &gFonts[kFont_GRYLIT];
            gPending_entry = -1;
            do {
                key = PDAnyKeyDown();
                if (key != -1 && key != 63) {
                    for (i = 27; i <= 64; i++) {
                        if (gKey_mapping[i] == key && gKey_defns[gCurrent_key] != i) {
                            for (j = 0; j < BR_ASIZE(gKey_defns); j++) {
                                if (gKey_defns[j] == i) {
                                    gKey_mapping[i] = -2;
                                    gPending_entry = j;
                                    break;
                                }
                            }
                            if (gPending_entry < 0) {
                                DRS3StartSound(gEffects_outlet, 3100);
                                key = -1;
                                break;
                            }
                        }
                    }
                }
                CyclePollKeys();
                PollKeys();
                if ((PDGetTotalTime() / 100) & 1) {
                    TransDRPixelmapText(gBack_screen, key_x, y, font, gKey_names[gKey_mapping[gKey_defns[gCurrent_key]] + 2], 640);
                } else {
                    BrPixelmapRectangleFill(gBack_screen, key_x, y, end_box - key_x, font->height, 0);
                }
                PDScreenBufferSwap(0);
            } while (key == -1 && !EitherMouseButtonDown());
            DRS3StartSound(gEffects_outlet, 3004);
            WaitForNoKeys();
            if (key != 63 && key != -1) {
                gKey_mapping[gKey_defns[gCurrent_key]] = key;
            }
            if (gPending_entry >= 0) {
                *pCurrent_choice = gPending_entry + 4;
                gCurrent_key = gPending_entry;
            }
        }
    } else {
        disallowed = -1;
        if (*pCurrent_choice == 0) {
            for (i = 0; i < BR_ASIZE(gKey_defns); i++) {
                if (gKey_mapping[gKey_defns[i]] == -2) {
                    disallowed = i;
                    break;
                }
            }
        }
        if (disallowed < 0) {
            DontLetFlicFuckWithPalettes();
            TurnFlicTransparencyOn();
            RunFlicAt(
                gThe_interface_spec__options->pushed_flics[DR_FF(*pCurrent_choice)].flic_index,
                gThe_interface_spec__options->pushed_flics[DR_FF(*pCurrent_choice)].x[gGraf_data_index],
                gThe_interface_spec__options->pushed_flics[DR_FF(*pCurrent_choice)].y[gGraf_data_index]);
            TurnFlicTransparencyOff();
            LetFlicFuckWithPalettes();
        }
        switch (*pCurrent_choice) {
        case 0:
            if (disallowed >= 0) {
                *pCurrent_choice = disallowed + 4;
                *pCurrent_mode = 1;
                gCurrent_key = disallowed;
                gMouse_in_use = 0;
                DRS3StartSound(gEffects_outlet, 3100);
                return 0;
            } else {
                return 1;
            }
        case 1:
            *pCurrent_choice = -1;
            return 1;
        case 2:
            SetKeysToDefault();
            break;
        case 3:
            return 1;
        }
    }
    return 0;
}

// IDA: int __usercall MouseyClickBastard@<EAX>(int *pCurrent_choice@<EAX>, int *pCurrent_mode@<EDX>, int pX_offset@<EBX>, int pY_offset@<ECX>)
// FUNCTION: CARM95 0x0049b4bd
int MouseyClickBastard(int* pCurrent_choice, int* pCurrent_mode, int pX_offset, int pY_offset) {
    int i;
    int x_coord;
    int y_coord;

    if (gCurrent_key < 0) {
        GetMousePosition(&x_coord, &y_coord);
        for (i = gRadio_bastards__options[12].count - 1; i >= 0; i--) {
            if (x_coord + 3 >= gRadio_bastards__options[12].left[i]) {
                DRS3StartSound(gEffects_outlet, 3000);
                ChangeKeyMapIndex(i);
                RadioChanged(12, i);
                break;
            }
        }
    } else {
        KeyAssignGoAhead(pCurrent_choice, pCurrent_mode);
    }
    return 0;
}

// IDA: void __cdecl DrawInitialKMRadios()
// FUNCTION: CARM95 0x0049b56c
void DrawInitialKMRadios(void) {
    int i;

    RemoveTransientBitmaps(1);
    DontLetFlicFuckWithPalettes();
    TurnFlicTransparencyOn();
    PlayRadioOn2(12, gKey_map_index);
    gRadio_bastards__options[12].current_value = gKey_map_index;
    TurnFlicTransparencyOff();
    LetFlicFuckWithPalettes();
}

// IDA: void __cdecl DoControlOptions()
// FUNCTION: CARM95 0x0049be2c
void DoControlOptions(void) {
    // GLOBAL: CARM95 0x0051a658
    static tFlicette flicker_on[4] = {
        { 177, { 51, 102 }, { 166, 398 } },
        { 177, { 112, 224 }, { 166, 398 } },
        { 177, { 173, 346 }, { 166, 398 } },
        { 177, { 234, 468 }, { 166, 398 } },
    };
    // GLOBAL: CARM95 0x0051a6a8
    static tFlicette flicker_off[4] = {
        { 176, { 51, 102 }, { 166, 398 } },
        { 176, { 112, 224 }, { 166, 398 } },
        { 176, { 173, 346 }, { 166, 398 } },
        { 176, { 234, 468 }, { 166, 398 } },
    };
    // GLOBAL: CARM95 0x0051a6f8
    static tFlicette push[4] = {
        { 172, { 51, 102 }, { 166, 398 } },
        { 175, { 112, 224 }, { 166, 398 } },
        { 174, { 173, 346 }, { 166, 398 } },
        { 173, { 234, 468 }, { 166, 398 } },
    };
    // GLOBAL: CARM95 0x0051a748
    static tMouse_area mouse_areas[5] = {
        { { 51, 102 }, { 166, 398 }, { 102, 204 }, { 187, 449 }, 0, 0, 0, NULL },
        { { 112, 224 }, { 166, 398 }, { 164, 328 }, { 187, 449 }, 1, 0, 0, NULL },
        { { 173, 346 }, { 166, 398 }, { 225, 450 }, { 187, 449 }, 2, 0, 0, NULL },
        { { 234, 468 }, { 166, 398 }, { 286, 572 }, { 187, 449 }, 3, 0, 0, NULL },
        { { 45, 90 }, { 33, 79 }, { 285, 570 }, { 159, 382 }, 4, 1, 0, MouseyClickBastard },
    };
    // GLOBAL: CARM95 0x0051a838
    static tInterface_spec interface_spec = {
        0, 170, 179, 0, 0, 0, 1,
        { -1, -1 }, { -1, 0 }, { 0, 4 }, { 3, 4 }, { NULL, KeyAssignLeft },
        { -1, -1 }, { 1, 0 }, { 0, 4 }, { 3, 4 }, { NULL, KeyAssignRight },
        { -1, -1 }, { 0, 0 }, { 0, 4 }, { 3, 4 }, { KeyAssignUp, KeyAssignUp },
        { -1, -1 }, { 0, 0 }, { 0, 4 }, { 3, 4 }, { KeyAssignDown, KeyAssignDown },
        { 1, 1 }, { KeyAssignGoAhead, KeyAssignGoAhead }, { 1, 1 },
        { 0, 0 }, NULL, DrawKeyAssignments, 0, NULL, DrawInitialKMRadios, NULL, 0,
        { 0, 0 }, NULL, 3, 1,
        COUNT_OF(flicker_on), flicker_on, flicker_off, push,
        COUNT_OF(mouse_areas), mouse_areas,
        0, NULL
    };
    int result;
    int swap_font_1 = 0;
    int swap_font_2 = 0;
    int swap_font_3 = 0;
    int second_time_around = 0;
    int orig_key_map_index;

    orig_key_map_index = gKey_map_index;
    gThe_interface_spec__options = &interface_spec;
    SaveOrigKeyMapping();
    LoadKeyNames();
    LoadFont(kFont_GRNDK);
    LoadFont(kFont_GRYDK);
    LoadFont(kFont_GRNLIT);
    LoadFont(kFont_GRYLIT);
    gPending_entry = -1;
    gKey_count = 18;
    gCurrent_key = (gKey_count + 1) / 2 - 1;
    do {
        result = DoInterfaceScreen(&interface_spec, second_time_around != 0, 0);
        if (result < 0) {
            FadePaletteDown();
            CalibrateJoysticks();
            FadePaletteDown();
            second_time_around = 1;
        }
    } while (result < 0);
    if (result != 0) {
        memcpy(gKey_mapping, gOrig_key_mapping, sizeof(gKey_mapping));
        gKey_map_index = orig_key_map_index;
    } else {
        SaveKeyMapping();
    }
    DisposeFont(9);
    DisposeFont(11);
    DisposeFont(10);
    DisposeFont(12);
    DisposeKeyNames();
    if (gProgram_state.racing) {
        FadePaletteDown();
    } else {
        RunFlic(171);
    }
}

// IDA: void __cdecl LoadSoundOptionsData()
// FUNCTION: CARM95 0x0049b5b2
void LoadSoundOptionsData(void) {

    gDials_pix = LoadPixelmap("DIALSTCK.PIX");
    if (gDials_pix == NULL) {
        FatalError(kFatalError_LoadDialsPix);
    }
}

// IDA: void __cdecl FreeSoundOptionsData()
// FUNCTION: CARM95 0x0049b5e6
void FreeSoundOptionsData(void) {

    BrPixelmapFree(gDials_pix);
}

// IDA: void __cdecl DrawDisabledOptions()
// FUNCTION: CARM95 0x0049b5ff
void DrawDisabledOptions(void) {
    br_pixelmap* image;

    PrintMemoryDump(0, "INSIDE OPTIONS");

#ifdef DETHRACE_FIX_BUGS
    if (!harness_game_config.sound_options)
#endif
    {
        // Disable sound options menu
        image = LoadPixelmap("NOSNDOPT.PIX");
        DisableChoice(0);
        if (image != NULL) {
            DRPixelmapRectangleMaskedCopy(gBack_screen, gCurrent_graf_data->sound_opt_disable_x,
                gCurrent_graf_data->sound_opt_disable_y, image, 0, 0, image->width, image->height);
            BrPixelmapFree(image);
        }
    }

    // Disable graphics options menu when in-game
    if (gProgram_state.track_spec.the_actor != NULL) {
        image = LoadPixelmap("NODETOPT.PIX");
        DisableChoice(1);
        if (image != NULL) {
            DRPixelmapRectangleMaskedCopy(gBack_screen, gCurrent_graf_data->graph_opt_disable_x,
                gCurrent_graf_data->graph_opt_disable_y, image, 0, 0, image->width, image->height);
            BrPixelmapFree(image);
        }
    }
}

enum { kCar_menu_traction, kCar_menu_transmission, kCar_menu_save };
static int car_menu_traction;
static tTransmission_mode car_menu_transmission;
static int car_menu_save_failed;

static void DrawCarSettings(int choice, int mode) {
    static char* names[] = { "Arcade auto", "Realistic auto", "Sequential manual" };
    static char* descriptions[] = { "Original automatic forward and reverse", "R - N - D; D shifts automatically", "R - N - 1 - 2 ... ; clutch optional" };
    int scale = gGraf_data_index == 0 ? 1 : 2;
    int width = gBack_screen->width;
    int height = gBack_screen->height;
    tDR_font* dim = &gFonts[kFont_GRYLIT];
    tDR_font* title = &gFonts[kFont_GRNLIT];

    BrPixelmapRectangleFill(gBack_screen, 0, 0, width, height, 0);
    TransDRPixelmapText(gBack_screen, 18 * scale, 12 * scale, title, "Car settings", width);
    for (int i = 0; i <= kCar_menu_save; ++i) {
        tDR_font* font = i == choice ? title : dim;
        int y = (36 + i * 19) * scale;
        if (i == choice) {
            TransDRPixelmapText(gBack_screen, 9 * scale, y, font, ">", width);
        }
        if (i == kCar_menu_traction) {
            TransDRPixelmapText(gBack_screen, 18 * scale, y, font, "Traction control", width);
            TransDRPixelmapText(gBack_screen, 152 * scale, y, font, car_menu_traction ? "On" : "Off", width);
        } else if (i == kCar_menu_transmission) {
            TransDRPixelmapText(gBack_screen, 18 * scale, y, font, "Transmission", width);
            TransDRPixelmapText(gBack_screen, 152 * scale, y, font, names[car_menu_transmission], width);
        } else {
            TransDRPixelmapText(gBack_screen, 18 * scale, y, font, "Save and return", width);
        }
    }
    TransDRPixelmapText(gBack_screen, 18 * scale, 112 * scale, dim, descriptions[car_menu_transmission], width);
    TransDRPixelmapText(gBack_screen, 18 * scale, 127 * scale, dim, "Left / right bracket: shift down / up", width);
    TransDRPixelmapText(gBack_screen, 18 * scale, 141 * scale, dim, "Wheel: Controls > Joystick > Button bindings", width);
    TransDRPixelmapText(gBack_screen, 18 * scale, 155 * scale, dim, "Single-player only", width);
    TransDRPixelmapText(gBack_screen, 18 * scale, 182 * scale, dim,
        car_menu_save_failed ? "Could not save car-settings.ini" : "Arrows: edit    Enter: select    Esc: cancel", width);
}

static int ChangeCarSetting(int choice, int direction) {
    if (choice == kCar_menu_traction) {
        car_menu_traction = !car_menu_traction;
    } else if (choice == kCar_menu_transmission) {
        car_menu_transmission = (car_menu_transmission + direction + eTransmission_count) % eTransmission_count;
    } else {
        return 0;
    }
    car_menu_save_failed = 0;
    DRS3StartSound(gEffects_outlet, 3000);
    return 0;
}

static int CarSettingLeft(int* choice, int* mode) {
    return ChangeCarSetting(*choice, -1);
}

static int CarSettingRight(int* choice, int* mode) {
    return ChangeCarSetting(*choice, 1);
}

static int ConfirmCarSettings(int* choice, int* mode) {
    int change_mode = car_menu_transmission != harness_game_config.transmission_mode;
    if (*choice != kCar_menu_save) {
        return ChangeCarSetting(*choice, 1);
    }
    car_menu_save_failed = !Harness_SaveCarSettings(car_menu_traction, car_menu_transmission);
    if (!car_menu_save_failed && change_mode && gNet_mode == eNet_mode_none) {
        ResetCarTransmission();
    }
    return !car_menu_save_failed;
}

static void StartCarSettings(void) {
    DrawCarSettings(0, 0);
    PDScreenBufferSwap(0);
    EnsurePaletteUp();
}

static void DoCarSettings(void) {
    tInterface_spec spec = { 0 };
    spec.move_left_proc[0] = CarSettingLeft;
    spec.move_right_proc[0] = CarSettingRight;
    spec.move_up_delta[0] = -1;
    spec.move_down_delta[0] = 1;
    spec.move_up_max[0] = kCar_menu_save;
    spec.move_down_max[0] = kCar_menu_save;
    spec.go_ahead_allowed[0] = 1;
    spec.go_ahead_proc[0] = ConfirmCarSettings;
    spec.escape_allowed[0] = 1;
    spec.escape_code = -1;
    spec.draw_proc = DrawCarSettings;
    spec.start_proc2 = StartCarSettings;
    spec.dont_save_or_load = 1;
    car_menu_traction = harness_game_config.traction_control;
    car_menu_transmission = harness_game_config.transmission_mode;
    car_menu_save_failed = 0;
    DoInterfaceScreen(&spec, 0, 0);
}

enum { kOptions_car = 3, kOptions_cancel };

static void DrawCarOptionsButton(int choice, int mode) {
    int scale = gGraf_data_index == 0 ? 1 : 2;
    int y = gGraf_data_index == 0 ? 156 : 374;
    tDR_font* font = &gFonts[choice == kOptions_car ? kFont_GRNLIT : kFont_GRYLIT];
    char label[] = "Car settings";
    BrPixelmapRectangleFill(gBack_screen, 144 * scale, y, 128 * scale, (gGraf_data_index == 0 ? 17 : 42), 0);
    TransDRPixelmapText(gBack_screen, 208 * scale - DRTextWidth(font, label) / 2,
        y + (gGraf_data_index == 0 ? 5 : 12), font, label, gBack_screen->width);
}

// IDA: void __cdecl DoOptions()
// FUNCTION: CARM95 0x0049b705
void DoOptions(void) {
    // GLOBAL: CARM95 0x0051a968
    static tFlicette flicker_on[5] = {
        { 43, { 57, 114 }, { 41, 98 } },
        { 43, { 57, 114 }, { 78, 187 } },
        { 43, { 57, 114 }, { 114, 274 } },
        { -1, { 0, 0 }, { 0, 0 } },
        { 43, { 57, 114 }, { 154, 370 } }
    };
    // GLOBAL: CARM95 0x0051a9b8
    static tFlicette flicker_off[5] = {
        { 42, { 57, 114 }, { 41, 98 } },
        { 42, { 57, 114 }, { 78, 187 } },
        { 42, { 57, 114 }, { 114, 274 } },
        { -1, { 0, 0 }, { 0, 0 } },
        { 42, { 57, 114 }, { 154, 370 } },
    };
    // GLOBAL: CARM95 0x0051aa08
    static tFlicette push[5] = {
        { 144, { 57, 114 }, { 41, 98 } },
        { 146, { 57, 114 }, { 78, 187 } },
        { 145, { 57, 114 }, { 114, 274 } },
        { -1, { 0, 0 }, { 0, 0 } },
        { 45, { 57, 114 }, { 154, 370 } },
    };
    // GLOBAL: CARM95 0x0051aa58
    static tMouse_area mouse_areas[5] = {
        { { 57, 114 }, { 41, 98 }, { 123, 246 }, { 62, 149 }, 0, 0, 0, NULL },
        { { 57, 114 }, { 78, 187 }, { 123, 246 }, { 99, 238 }, 1, 0, 0, NULL },
        { { 57, 114 }, { 114, 274 }, { 123, 246 }, { 135, 324 }, 2, 0, 0, NULL },
        { { 140, 280 }, { 154, 370 }, { 275, 550 }, { 175, 420 }, kOptions_car, 0, 0, NULL },
        { { 57, 114 }, { 154, 370 }, { 123, 246 }, { 175, 420 }, kOptions_cancel, 0, 0, NULL },
    };
    // GLOBAL: CARM95 0x0051ab18
    static tInterface_spec interface_spec = {
        0,
        140,
        0,
        141,
        141,
        141,
        1,
        { -1, 0 },
        { 0, 0 },
        { 0, 0 },
        { 0, 0 },
        { NULL, NULL },
        { -1, 0 },
        { 0, 0 },
        { 0, 0 },
        { 0, 0 },
        { NULL, NULL },
        { -1, 0 },
        { -1, 0 },
        { 0, 0 },
        { kOptions_cancel, 0 },
        { NULL, NULL },
        { -1, 0 },
        { 1, 0 },
        { 0, 0 },
        { kOptions_cancel, 0 },
        { NULL, NULL },
        { 1, 1 },
        { NULL, NULL },
        { 1, 1 },
        { NULL, NULL },
        NULL,
        DrawCarOptionsButton,
        0,
        NULL,
        DrawDisabledOptions,
        NULL,
        0,
        { 0, 0 },
        NULL,
        kOptions_cancel,
        1,
        COUNT_OF(flicker_on),
        flicker_on,
        flicker_off,
        push,
        COUNT_OF(mouse_areas),
        mouse_areas,
        0,
        NULL,
    };
    int result;

    PrintMemoryDump(0, "BEFORE ENTERING OPTIONS");
    LoadFont(kFont_GRNLIT);
    LoadFont(kFont_GRYLIT);
    PreloadBunchOfFlics(1);
    result = DoInterfaceScreen(&interface_spec, 0, gProgram_state.track_spec.the_actor ? 2 : 1);
    switch (result) {
    case 0:
        DoSoundOptions();
        break;
    case 1:
        DoGraphicsOptions();
        break;
    case 2:
        DoControlOptions();
        break;
    case kOptions_car:
        DoCarSettings();
        break;
    default:
        // Cancel or Escape has no submenu to dispatch.
        break;
    }
    UnlockBunchOfFlics(1);
    PrintMemoryDump(0, "AFTER ENTERING OPTIONS");
}
