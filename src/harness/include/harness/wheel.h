#ifndef HARNESS_WHEEL_H
#define HARNESS_WHEEL_H

#include <stdint.h>

typedef enum tWheel_control {
    eWheel_steering,
    eWheel_throttle,
    eWheel_brake,
    eWheel_handbrake,
    eWheel_clutch,
    eWheel_control_count,
} tWheel_control;

typedef struct tWheel_axis_config {
    char device[256];
    int axis;
    int min;
    int max;
    int invert;
} tWheel_axis_config;

typedef struct tWheel_axis_capture {
    char device[256];
    int axis;
    int rest;
    int moved;
} tWheel_axis_capture;

typedef struct tWheel_bindings {
    tWheel_axis_config axes[eWheel_control_count];
    int steering_center;
    unsigned int overrides;
} tWheel_bindings;

enum { kWheelButtonCount = 33, kWheelRawUnavailable = 32768 };
typedef uint64_t tWheel_button_mask;

typedef struct tWheel_button_binding {
    char device[256];
    int index; // -1 means unbound
    int hat_mask; // 0 for a button, otherwise a cardinal POV direction
} tWheel_button_binding;

int Wheel_CaptureMovement(int rest, int raw);
void Wheel_AssignCapturedAxis(tWheel_bindings* bindings, tWheel_control control, const tWheel_axis_capture* capture);
int Wheel_SetSteeringCenter(tWheel_bindings* bindings, int raw);

// Steering is positive to the right, with full lock at +/-65535.
int Wheel_MapSteering(int raw, const tWheel_axis_config* axis, int center, int rotation, int lock);
// Signed physical-side angle, using the same calibration and dead zone as steering input.
float Wheel_SteeringDegrees(int raw, const tWheel_axis_config* axis, int center, int rotation);
enum { kWheelSoftLockMaxGain = 15 };
// The angle and velocity use game coordinates, positive to the right. Lock is total travel.
float Wheel_SoftLockForce(float angle, float velocity, int lock, int wall_degrees, int gain_percent);
float Wheel_MixSoftLock(float road, float wall, float angle, int lock, int wall_degrees);
// Pedals use the game's scale, with -1 meaning released.
int Wheel_MapPedal(int raw, const tWheel_axis_config* axis);
float Wheel_PedalFraction(int input);


typedef struct tWheel_column_moments {
    float sat;
    float mechanical_trail;
    float jacking;
    float scrub;
} tWheel_column_moments;

// Fx forward, Fy right, Fz compressive; steering is left-positive and moment is right-positive.
void Wheel_AddColumnContact(tWheel_column_moments* moments, float fx, float fy, float fz,
    float grip, float slip, float steer_sine, int right_wheel);
float Wheel_ColumnSignal(const tWheel_column_moments* moments, float reference_load, float speed);
float Wheel_LimitRoadTorque(float torque, int gain_percent, int* clipped);

enum { kWheelFFBBaseHz = 25, kWheelFFBMaxHz = 250 };
typedef struct tWheel_ffb_ramp {
    float from;
    float target;
    unsigned int start_ms;
    unsigned int duration_ms;
} tWheel_ffb_ramp;

float Wheel_FFBRampValue(const tWheel_ffb_ramp* ramp, unsigned int now);
void Wheel_FFBRampTo(tWheel_ffb_ramp* ramp, float target, unsigned int now, unsigned int duration_ms);
unsigned int Wheel_FFBIntervalMs(unsigned int hz, unsigned int* fraction);
float Wheel_ColumnDampingScale(float front_load, float reference_load, float speed);
float Wheel_ColumnDamping(float wheel_speed, float scale);
// Steering and yaw response use left-positive road-wheel tangents; output is right-positive.
float Wheel_YawCueTorque(float base, float steer_tangent, float yaw_tangent, float speed,
    float front_slip, float rear_slip);
int Wheel_ForceLevel(float torque, int gain_percent, int invert);

#endif
