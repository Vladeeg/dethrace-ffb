#include "harness/wheel.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void Check(int result, int expected, int tolerance, const char* description) {
    if (abs(result - expected) > tolerance) {
        fprintf(stderr, "%s: got %d, expected %d (+/-%d)\n", description, result, expected, tolerance);
        exit(EXIT_FAILURE);
    }
}

int main(void) {
    tWheel_axis_config axis = { "", 0, -32768, 32767, 0 };

    Check(Wheel_MapSteering(0, &axis, 0, 900, 540), 0, 0, "center");
    Check(Wheel_MapSteering(100, &axis, 0, 900, 540), 0, 0, "center dead zone");
    Check(Wheel_MapSteering(3277, &axis, 0, 900, 540), 10430, 2, "+45 degrees at 900/540");
    Check(Wheel_MapSteering(-3277, &axis, 0, 900, 540), -10430, 2, "-45 degrees at 900/540");
    Check(Wheel_MapSteering(20000, &axis, 0, 900, 540), 65535, 0, "saturate before physical end");
    Check(Wheel_MapSteering(-32768, &axis, 0, 1080, 1080), -65535, 0, "full left at 1080/1080");
    Check(Wheel_MapSteering(32767, &axis, 0, 1080, 1080), 65535, 0, "full right at 1080/1080");
    Check(Wheel_MapSteering(16384, &axis, 0, 1080, 1080), 32603, 2, "half travel at 1080/1080");

    axis.min = -16000;
    axis.max = 24000;
    axis.invert = 1;
    Check(Wheel_MapSteering(1000, &axis, 1000, 1080, 1080), 0, 0, "calibrated center");
    Check(Wheel_MapSteering(24000, &axis, 1000, 1080, 1080), -65535, 0, "inverted steering");
    Check(Wheel_MapSteering(-18000, &axis, 1000, 1080, 1080), 65535, 0, "clamped inverted steering");
    Check(Wheel_MapPedal(24000, &axis), -1, 0, "inverted pedal at rest");
    Check(Wheel_MapPedal(-16000, &axis), 65535, 0, "inverted pedal fully pressed");
    axis.invert = 0;
    Check(Wheel_MapPedal(-16000, &axis), -1, 0, "pedal at rest");
    Check(Wheel_MapPedal(-15800, &axis), -1, 0, "pedal dead zone");
    Check(Wheel_MapPedal(4000, &axis), 32436, 2, "pedal halfway");
    Check(Wheel_MapPedal(32767, &axis), 65535, 0, "clamped pedal");

    Check(Wheel_ForceLevel(-1.f, 10, 1), 3276, 0, "FFB inversion");
    Check(Wheel_ForceLevel(2.f, 10, 0), 3276, 0, "torque caps at configured gain");
    Check(Wheel_ForceLevel(1.f, 0, 0), 0, 0, "zero gain");

    Check(Wheel_ForceLevel(0.4f, 25, 0), 3276, 0, "FFB gain scales an already-shaped signal");
    Check(Wheel_ForceLevel(0.4f, 100, 0), 13106, 0, "100 percent FFB gain preserves signal level");

    axis.min = -32768;
    axis.max = 32767;
    Check((int)(Wheel_SteeringDegrees(20269, &axis, 0, 900) * 10.f), 2775, 1, "soft lock uses calibrated one-sided degrees");
    axis.invert = 1;
    Check((int)Wheel_SteeringDegrees(32767, &axis, 0, 900), -450, 0, "inverted steering flips physical angle");
    Check((int)(Wheel_MixSoftLock(0.1f, 0.f, 260.f, 540, 25) * 1000.f), 100, 1, "road torque unaffected before the fade");
    Check((int)(Wheel_MixSoftLock(0.1f, 0.f, 267.5f, 540, 25) * 1000.f), 50, 1, "outward road torque fades before the edge");
    Check((int)(Wheel_MixSoftLock(0.1f, 0.f, 270.f, 540, 25) * 1000.f), 0, 0, "no outward road torque at the edge");
    Check((int)(Wheel_SoftLockForce(270.f, 180.f, 540, 25, 12) * 1000.f), 0, 0, "zero lock torque before overtravel");
    Check((int)(Wheel_SoftLockForce(271.f, 180.f, 540, 25, 12) * 1000000.f), -560, 1, "gentle start at one degree overtravel");
    Check((int)(Wheel_SoftLockForce(282.5f, 180.f, 540, 25, 12) * 1000.f), -60, 1, "right stop halfway up its ramp");
    Check((int)(Wheel_SoftLockForce(-282.5f, -180.f, 540, 25, 12) * 1000.f), 60, 1, "left stop is symmetric");
    Check((int)(Wheel_SoftLockForce(295.f, 36.f, 540, 25, 12) * 1000.f), -60, 1, "low speed softens engagement");
    Check((int)(Wheel_SoftLockForce(295.f, 180.f, 540, 25, 80) * 1000.f), -150, 1, "old high gain safely capped");
    Check((int)(Wheel_SoftLockForce(295.f, 3.f, 540, 25, 80) * 1000.f), 0, 0, "ignore tiny velocity near rest");
    Check((int)(Wheel_SoftLockForce(295.f, 0.f, 540, 25, 80) * 1000.f), 0, 0, "no spring at rest");
    Check((int)(Wheel_SoftLockForce(295.f, -180.f, 540, 25, 80) * 1000.f), 0, 0, "no torque on return from right stop");
    Check((int)(Wheel_SoftLockForce(-295.f, 180.f, 540, 25, 80) * 1000.f), 0, 0, "no torque on return from left stop");
    Check(Wheel_ForceLevel(Wheel_MixSoftLock(-1.f, -0.15f, 295.f, 540, 25), 100, 0), -4915, 1,
        "full wall fades out road torque and is limited to 15 percent of the SDL2 command range");

    for (int angle = -540; angle <= 540; angle += 5) {
        for (int speed = -720; speed <= 720; speed += 10) {
            float power = Wheel_SoftLockForce((float)angle, (float)speed, 720, 25, 80) * speed;
            Check(power <= 0.f, 1, 0, "wall never accelerates measured wheel motion");
        }
    }

    Check((int)(Wheel_YawCueTorque(0.6f, 0.20f, 0.20f, 15.f, 0.1f, 0.1f) * 1000.f), 600, 1,
        "matching yaw preserves base torque");
    Check((int)(Wheel_YawCueTorque(0.6f, 0.20f, 0.02f, 15.f, 0.19f, 0.02f) * 1000.f), 492, 1,
        "front slip with yaw deficit gently lightens the wheel");
    Check((int)(Wheel_YawCueTorque(0.6f, 0.20f, 0.02f, 15.f, 0.02f, 0.02f) * 1000.f), 600, 1,
        "ordinary response lag without front slip is not understeer");
    Check((int)(Wheel_YawCueTorque(0.f, -0.25f, 0.20f, 15.f, 0.02f, 0.25f) * 1000.f), 200, 1,
        "left yaw cues right countersteer even after crossing center");
    Check((int)(Wheel_YawCueTorque(0.f, 0.25f, -0.20f, 15.f, 0.02f, -0.25f) * 1000.f), -200, 1,
        "right yaw cues left countersteer");
    Check((int)(Wheel_YawCueTorque(0.f, 0.f, 0.20f, 15.f, 0.02f, 0.02f) * 1000.f), 0, 0,
        "no added moment without rear slip");
    Check((int)(Wheel_YawCueTorque(0.f, 0.f, 0.20f, 2.f, 0.02f, 0.25f) * 1000.f), 0, 0,
        "no yaw cue at walking pace");
    Check((int)(Wheel_YawCueTorque(0.95f, 0.f, 0.20f, 15.f, 0.02f, 0.25f) * 1000.f), 1150, 1,
        "combined torque keeps headroom until limiting");
    Check((int)(Wheel_LimitRoadTorque(0.4f, 150, NULL) * 1000.f), 600, 1, "road torque scales linearly below saturation");
    {
        int clipped;
        Check((int)(Wheel_LimitRoadTorque(-0.6f, 200, &clipped) * 1000.f), -1000, 0, "clips only after FFB gain");
        Check(clipped, 1, 0, "report hard clipping to the meter");
        Check((int)(Wheel_LimitRoadTorque(0.5f, 200, &clipped) * 1000.f), 1000, 0, "reaches limit exactly");
        Check(clipped, 0, 0, "exact full-scale value was not clipped");
        Check((int)(Wheel_LimitRoadTorque(2.f, 15, &clipped) * 1000.f), 300, 1, "low FFB gain preserves peaks from the tyre model");
        Check(clipped, 0, 0, "no clip at low gain");
        Check((int)Wheel_LimitRoadTorque(2.f, 0, &clipped), 0, 0, "zero gain mutes road torque");
        Check(clipped, 0, 0, "no clip when muted");
    }
    {
        tWheel_ffb_ramp ramp = { 0 };
        unsigned int start = UINT_MAX - 15;
        Wheel_FFBRampTo(&ramp, -0.5f, start, 0);
        Check((int)(Wheel_FFBRampValue(&ramp, start) * 1000.f), -500, 0, "direct output is immediate");
        Wheel_FFBRampTo(&ramp, 0.5f, start, 40);
        Check((int)(Wheel_FFBRampValue(&ramp, start + 10) * 1000.f), -250, 0, "first 100 Hz sample");
        Check((int)(Wheel_FFBRampValue(&ramp, start + 20) * 1000.f), 0, 0, "linear midpoint across clock wrap");
        Check((int)(Wheel_FFBRampValue(&ramp, start + 30) * 1000.f), 250, 0, "third 100 Hz sample");
        Check((int)(Wheel_FFBRampValue(&ramp, start + 100) * 1000.f), 500, 0, "hold endpoint, never extrapolate");
        Wheel_FFBRampTo(&ramp, -1.f, start + 30, 40);
        Check((int)(Wheel_FFBRampValue(&ramp, start + 30) * 1000.f), 250, 0, "early target replacement is continuous");
        Check((int)(Wheel_FFBRampValue(&ramp, start + 70) * 1000.f), -1000, 0, "reach new endpoint");
    }
    {
        tWheel_ffb_ramp ramp = { 0 };
        unsigned int fraction = 0;
        unsigned int elapsed = 0;
        Wheel_FFBRampTo(&ramp, 1.f, 0, 40);
        for (int tick = 1; tick <= 10; ++tick) {
            elapsed += Wheel_FFBIntervalMs(250, &fraction);
            Check(elapsed, tick * 4, 0, "250 Hz uses 4 ms intervals");
            Check((int)(Wheel_FFBRampValue(&ramp, elapsed) * 1000.f), tick * 100, 1,
                "250 Hz subdivides the same physics-length ramp");
        }
    }
    for (unsigned int rate = kWheelFFBBaseHz; rate <= kWheelFFBMaxHz; rate += kWheelFFBBaseHz) {
        unsigned int fraction = 0;
        unsigned int elapsed = 0;
        for (unsigned int tick = 0; tick < rate; ++tick) {
            elapsed += Wheel_FFBIntervalMs(rate, &fraction);
            Check(elapsed, (tick + 1) * 1000 / rate, 0, "FFB deadlines do not drift from nominal rate");
        }
    }

    {
        tWheel_column_moments column = { 0 };
        Wheel_AddColumnContact(&column, 0.f, -1000.f, 3000.f, 1800.f, 0.f, 0.1f, 0);
        Check((int)column.sat, 55, 1, "pneumatic SAT restores against lateral force");
        Check((int)column.mechanical_trail, 22, 1, "mechanical trail is a separate term");
        Check((int)(column.jacking * 10.f), 54, 1, "caster jacking scales with load and steering");
        Check((int)(Wheel_ColumnSignal(&column, 5000.f, 15.f) * 1000.f), 206, 1, "four column terms share an output scale");
        Check((int)(Wheel_ColumnSignal(&column, 5000.f, 0.f) * 1000.f), 0, 0, "column is silent at rest");
    }
    {
        tWheel_column_moments column = { 800.f, 0.f, 0.f, 0.f };
        tWheel_column_moments sliding = { 0 };
        Check((int)(Wheel_ColumnSignal(&column, 5000.f, 15.f) * 1000.f), 2000, 1, "retain overloaded torque until FFB gain and limiting");
        Wheel_AddColumnContact(&sliding, 0.f, -1000.f, 3000.f, 1800.f, 0.226893f, 0.f, 0);
        Check((int)sliding.sat, 10, 1, "smooth grip spreads pneumatic trail loss over wider slip");
    }
    {
        tWheel_column_moments column = { 0 };
        Wheel_AddColumnContact(&column, -1000.f, -1000.f, 3000.f, 1000.f, 0.f, 0.f, 0);
        Check((int)column.sat, 22, 1, "longitudinal grip usage reduces pneumatic SAT");
        Wheel_AddColumnContact(&column, -1000.f, 1000.f, 3000.f, 1000.f, 0.f, 0.f, 1);
        Check((int)column.scrub, 0, 0, "symmetric braking cancels scrub moments");
    }
    {
        tWheel_column_moments column = { 0 };
        Wheel_AddColumnContact(&column, -2000.f, -1000.f, 3000.f, 3000.f, 0.3f, 0.f, 0);
        Wheel_AddColumnContact(&column, -1000.f, -1000.f, 3000.f, 3000.f, 0.3f, 0.f, 1);
        Check((int)column.sat, 0, 0, "pneumatic SAT vanishes in a large slide");
        Check((int)column.mechanical_trail, 44, 1, "mechanical trail remains in a slide");
        Check((int)column.scrub, -15, 1, "asymmetric braking produces a scrub moment");
        Wheel_AddColumnContact(&column, -1000.f, -1000.f, 0.f, 1800.f, 0.f, 0.1f, 0);
        Check((int)column.sat, 0, 0, "unloaded tyre cannot create SAT");
    }
    Check((int)(Wheel_ColumnDampingScale(0.f, 5000.f, 15.f) * 1000.f), 0, 0, "no damping when both front tyres unload");
    Check((int)(Wheel_ColumnDampingScale(5000.f, 5000.f, 0.f) * 1000.f), 0, 0, "no damping while parked");
    Check((int)(Wheel_ColumnDamping(200.f, 1.f) * 1000.f), -120, 1, "bounded damper resists rightward motion");
    Check((int)(Wheel_ColumnDamping(-200.f, 0.5f) * 1000.f), 60, 1, "damper resists leftward motion at half load");
    Check((int)(Wheel_ColumnDamping(0.f, 1.f) * 1000.f), 0, 0, "damper creates no holding torque");

    {
        tWheel_bindings bindings = { 0 };
        const tWheel_axis_capture steering = { "Wheelbase", 2, 150, 10000 };
        const tWheel_axis_capture throttle = { "Pedals", 0, -2000, 18000 };
        const tWheel_axis_capture brake = { "Other USB device", 1, 22000, 4000 };
        Check(Wheel_CaptureMovement(30000, 29000), 0, 0, "ignore small axis motion during capture");
        Check(Wheel_CaptureMovement(30000, 20000), 10000, 0, "capture detects decreasing axis motion");
        Wheel_AssignCapturedAxis(&bindings, eWheel_steering, &steering);
        Check(bindings.steering_center, 150, 0, "captured wheel center");
        Check(Wheel_MapSteering(150, &bindings.axes[eWheel_steering], bindings.steering_center, 900, 540), 0, 0, "captured wheel starts centered");
        Wheel_AssignCapturedAxis(&bindings, eWheel_throttle, &throttle);
        Check(Wheel_MapPedal(-2000, &bindings.axes[eWheel_throttle]), -1, 0, "captured pedal can arm at a nonstandard release position");
        Wheel_AssignCapturedAxis(&bindings, eWheel_brake, &brake);
        Check(bindings.axes[eWheel_brake].invert, 1, 0, "negative travel automatically inverts pedal");
        Check(Wheel_MapPedal(22000, &bindings.axes[eWheel_brake]), -1, 0, "captured inverted pedal is released");
        Check(bindings.axes[eWheel_throttle].axis, 0, 0, "separate brake capture does not overwrite throttle");
        Check((int)bindings.overrides, 7, 0, "all edited controls are saved");
        Wheel_AssignCapturedAxis(&bindings, eWheel_handbrake, &brake);
        Wheel_AssignCapturedAxis(&bindings, eWheel_clutch, &throttle);
        Check(bindings.axes[eWheel_handbrake].invert, 1, 0, "handbrake capture detects decreasing travel");
        Check(bindings.axes[eWheel_clutch].min, -2000, 0, "clutch capture keeps its own released endpoint");
        Check((int)bindings.overrides, 31, 0, "handbrake and clutch override independently");
        bindings.overrides = 1u << eWheel_brake;
        Check(Wheel_SetSteeringCenter(&bindings, -2000), 1, 0, "set center without rebinding axis");
        Check(Wheel_MapSteering(-2000, &bindings.axes[eWheel_steering], bindings.steering_center, 1080, 720), 0, 0,
            "recentering removes a persistent offset");
        Check(bindings.axes[eWheel_steering].axis, 2, 0, "preserve original steering axis");
        Check(strcmp(bindings.axes[eWheel_steering].device, "Wheelbase"), 0, 0, "preserve original steering device");
        Check((int)bindings.overrides, (1 << eWheel_brake) | (1 << eWheel_steering), 0, "persist the new center without changing other overrides");
        Check(Wheel_SetSteeringCenter(&bindings, 31500), 0, 0, "reject near-endpoint recentering");
        Check(bindings.steering_center, -2000, 0, "keep old center on invalid sample");
        Check((int)(Wheel_PedalFraction(-1) * 1000.f), 0, 0, "released auxiliary axis is inactive");
        Check((int)(Wheel_PedalFraction(32768) * 1000.f), 500, 1, "auxiliary axes preserve half travel");
        Check((int)(Wheel_PedalFraction(65535) * 1000.f), 1000, 0, "auxiliary axes reach full travel");
    }

    puts("Wheel mapping and force feedback tests passed.");
    return EXIT_SUCCESS;
}
