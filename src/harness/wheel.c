#include "harness/wheel.h"
#include <math.h>
#include <string.h>

int Wheel_CaptureMovement(int rest, int raw) {
    int movement = raw > rest ? raw - rest : rest - raw;
    return movement >= 8192 ? movement : 0;
}

void Wheel_AssignCapturedAxis(tWheel_bindings* bindings, tWheel_control control, const tWheel_axis_capture* capture) {
    tWheel_axis_config* axis = &bindings->axes[control];
    axis->axis = capture->axis;
    memcpy(axis->device, capture->device, sizeof(axis->device));
    axis->invert = capture->moved < capture->rest;
    axis->min = -32768;
    axis->max = 32767;
    if (control == eWheel_steering) {
        bindings->steering_center = capture->rest;
    } else if (axis->invert) {
        axis->max = capture->rest;
    } else {
        axis->min = capture->rest;
    }
    bindings->overrides |= 1u << control;
}

int Wheel_SetSteeringCenter(tWheel_bindings* bindings, int raw) {
    const tWheel_axis_config* axis = &bindings->axes[eWheel_steering];
    int margin = (axis->max - axis->min) / 8;
    if (axis->axis < 0 || raw <= axis->min + margin || raw >= axis->max - margin) {
        return 0;
    }
    bindings->steering_center = raw;
    bindings->overrides |= 1u << eWheel_steering;
    return 1;
}

static float RemoveDeadZone(float value, float dead_zone) {
    if (value <= dead_zone) {
        return 0.f;
    }
    if (value >= 1.f) {
        return 1.f;
    }
    return (value - dead_zone) / (1.f - dead_zone);
}

static float ClampTorque(float torque) {
    if (torque > 1.f) {
        return 1.f;
    }
    if (torque < -1.f) {
        return -1.f;
    }
    return torque >= -1.f ? torque : 0.f; // Reject NaN.
}

static float SteeringTravel(int raw, const tWheel_axis_config* axis, int center) {
    int left = raw < center;
    float half_travel = left ? (float)(center - raw) / (center - axis->min)
                             : (float)(raw - center) / (axis->max - center);
    // Use the same calibrated travel and 0.5% center dead zone for steering and soft lock.
    float amount = RemoveDeadZone(half_travel, 0.005f);
    return left != axis->invert ? -amount : amount;
}

int Wheel_MapSteering(int raw, const tWheel_axis_config* axis, int center, int rotation, int lock) {
    float demand = SteeringTravel(raw, axis, center) * rotation / lock;
    return (int)(ClampTorque(demand) * 65535.f);
}

float Wheel_SteeringDegrees(int raw, const tWheel_axis_config* axis, int center, int rotation) {
    return SteeringTravel(raw, axis, center) * (0.5f * rotation);
}

static float SmoothRamp(float x) {
    if (!(x > 0.f)) {
        return 0.f;
    }
    if (x >= 1.f) {
        return 1.f;
    }
    return x * x * (3.f - 2.f * x);
}

float Wheel_SoftLockForce(float angle, float velocity, int lock, int wall_degrees, int gain_percent) {
    const float release_speed = 6.f;
    const float full_speed = 66.f;
    float outward_speed = angle < 0.f ? -velocity : velocity;
    float edge = (angle < 0.f ? -angle : angle) - lock * 0.5f;
    float force;
    if (!(edge > 0.f && outward_speed > release_speed) || gain_percent <= 0 || wall_degrees <= 0) {
        return 0.f;
    }
    if (gain_percent > kWheelSoftLockMaxGain) {
        gain_percent = kWheelSoftLockMaxGain;
    }
    // A one-way brake: oppose travel further into the stop, never act as a loaded spring at rest or on return.
    force = SmoothRamp(edge / wall_degrees) * SmoothRamp((outward_speed - release_speed) / (full_speed - release_speed))
        * (gain_percent / 100.f);
    return angle < 0.f ? force : -force;
}

float Wheel_MixSoftLock(float road, float wall, float angle, int lock, int wall_degrees) {
    float limit = lock * 0.5f;
    float edge = (angle < 0.f ? -angle : angle) - limit;
    if (angle * road > 0.f) {
        // Fade outward road torque before the edge, rather than cutting it on the first frame beyond it.
        float fade_degrees = limit < 5.f ? limit : 5.f;
        road *= SmoothRamp(-edge / fade_degrees);
    }
    return road * (1.f - SmoothRamp(edge / wall_degrees)) + wall;
}

int Wheel_MapPedal(int raw, const tWheel_axis_config* axis) {
    float travel = (float)(axis->invert ? axis->max - raw : raw - axis->min) / (axis->max - axis->min);
    int value = (int)(RemoveDeadZone(travel, 0.01f) * 65535.f);
    return value > 0 ? value : -1;
}

float Wheel_PedalFraction(int input) {
    return input > 0 ? ClampTorque(input / 65535.f) : 0.f;
}

void Wheel_AddColumnContact(tWheel_column_moments* moments, float fx, float fy, float fz,
    float grip, float slip, float steer_sine, int right_wheel) {
    const float mechanical_trail = 0.022f;
    const float max_pneumatic_trail = 0.055f;
    const float jacking_arm = 0.018f;
    const float scrub_radius = right_wheel ? 0.015f : -0.015f;
    const float fade_start = 0.05235988f; // 3 degrees
    const float fade_end = 0.29670597f; // 17 degrees
    float pneumatic_fraction;
    if (!(fz > 0.f)) {
        return;
    }
    pneumatic_fraction = 1.f - SmoothRamp(((float)fabs(slip) - fade_start) / (fade_end - fade_start));
    if (grip > 0.f) {
        // Use delivered longitudinal force relative to available grip, not guessed wheel RPM.
        pneumatic_fraction *= 1.f - 0.6f * SmoothRamp(((float)fabs(fx) / grip - 0.35f) / 0.60f);
    }
    moments->sat -= fy * max_pneumatic_trail * pneumatic_fraction;
    moments->mechanical_trail -= fy * mechanical_trail;
    moments->jacking += fz * jacking_arm * steer_sine;
    moments->scrub -= fx * scrub_radius;
}

float Wheel_ColumnSignal(const tWheel_column_moments* moments, float reference_load, float speed) {
    const float steering_ratio = 14.f;
    const float reference_arm = 0.08f;
    float shaft_moment;
    float reference_shaft_moment;
    float torque;
    if (!(reference_load > 0.f)) {
        return 0.f;
    }
    shaft_moment = (moments->sat + moments->mechanical_trail + moments->jacking + moments->scrub) / steering_ratio;
    reference_shaft_moment = reference_load * (reference_arm / steering_ratio);
    torque = shaft_moment / reference_shaft_moment;
    // Retain overload until after adding the yaw cues.
    return torque * SmoothRamp((speed - 2.f) / 8.f);
}

float Wheel_LimitRoadTorque(float torque, int gain_percent, int* clipped) {
    torque *= gain_percent / 100.f;
    if (clipped != NULL) {
        *clipped = torque < -1.f || torque > 1.f;
    }
    return ClampTorque(torque);
}

float Wheel_FFBRampValue(const tWheel_ffb_ramp* ramp, unsigned int now) {
    unsigned int elapsed = now - ramp->start_ms;
    if (elapsed >= ramp->duration_ms) {
        return ramp->target;
    }
    return ramp->from + (ramp->target - ramp->from) * (elapsed / (float)ramp->duration_ms);
}

void Wheel_FFBRampTo(tWheel_ffb_ramp* ramp, float target, unsigned int now, unsigned int duration_ms) {
    // Start from the current interpolated value, even if the next sample arrived early.
    ramp->from = duration_ms ? Wheel_FFBRampValue(ramp, now) : target;
    ramp->target = target;
    ramp->start_ms = now;
    ramp->duration_ms = duration_ms;
}

unsigned int Wheel_FFBIntervalMs(unsigned int hz, unsigned int* fraction) {
    // Carry fractional milliseconds (13, 13, 14 at 75 Hz) without accumulating drift.
    unsigned int units = 1000 + *fraction;
    *fraction = units % hz;
    return units / hz;
}

float Wheel_ColumnDampingScale(float front_load, float reference_load, float speed) {
    if (!(front_load > 0.f && reference_load > 0.f)) {
        return 0.f;
    }
    return ClampTorque(front_load / reference_load) * SmoothRamp((speed - 2.f) / 8.f);
}

float Wheel_ColumnDamping(float wheel_speed, float scale) {
    float strength;
    if (!(scale > 0.f)) {
        return 0.f;
    }
    strength = 0.12f * ClampTorque(scale) * SmoothRamp(((float)fabs(wheel_speed) - 5.f) / 180.f);
    return wheel_speed > 0.f ? -strength : strength;
}

float Wheel_YawCueTorque(float base, float steer_tangent, float yaw_tangent, float speed,
    float front_slip, float rear_slip) {
    float fade = SmoothRamp((speed - 3.f) / 7.f);
    float expected = (float)fabs(steer_tangent);
    float actual = (float)fabs(yaw_tangent);
    float signed_response = steer_tangent < 0.f ? -yaw_tangent : yaw_tangent;
    float opposite = SmoothRamp(-signed_response / 0.035f);
    float front_gate = SmoothRamp(((float)fabs(front_slip) - 0.06981317f) / 0.10471976f);
    float rear_gate = SmoothRamp(((float)fabs(rear_slip) - 0.06981317f) / 0.13962634f);
    float deficit = SmoothRamp((expected - actual - 0.025f) / 0.125f) * (1.f - opposite) * front_gate;
    // Steering against an ongoing slide should not be counted as steering into the current yaw.
    float excess = SmoothRamp((actual - expected * (1.f - opposite) - 0.025f) / 0.125f) * rear_gate;
    float countersteer = (yaw_tangent < 0.f ? -0.2f : 0.2f) * excess;
    // The pneumatic trail already lightens at increasing slip; avoid an equally strong second reduction.
    return base * (1.f - 0.18f * fade * deficit) + fade * countersteer;
}

int Wheel_ForceLevel(float torque, int gain_percent, int invert) {
    if (gain_percent <= 0) {
        return 0;
    }
    if (gain_percent > 100) {
        gain_percent = 100;
    }
    return (int)(ClampTorque(torque) * (invert ? -32767.f : 32767.f) * gain_percent / 100.f);
}
