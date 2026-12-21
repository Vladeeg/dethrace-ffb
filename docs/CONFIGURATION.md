# Configuration

Dethrace looks for a `dethrace.ini` file in the [system preferences directory](https://wiki.libsdl.org/SDL2/SDL_GetPrefPath):
| Platform | Example Path                                                                 |
|----------|----------------------------------------------------------------------|
| Windows  | `C:\Users\<NAME>\AppData\Roaming\dethrace\dethrace.ini`                |
| macOS    | `/Users/<NAME>/Library/Application Support/dethrace/dethrace.ini`      |
| Linux    | `/home/<NAME>/.local/share/dethrace/dethrace.ini`                      |


If this file is not present, dethrace will run with default configuration and attempt to discover the correct Carmageddon directory to use (see below).

## Steering wheels and separate pedals (SDL2)

Enable wheel input in `dethrace.ini`. Bind steering, throttle, brake and optional
handbrake and clutch axes on the same device or on separate USB devices. Use the names and zero-based
axes reported by SDL2, not the Windows controller panel's axis numbering.

```ini
[Wheel]
Enabled = 1
SteeringDevice = My Wheelbase
SteeringAxis = 0
RotationDegrees = 900
SteeringLockDegrees = 540
ThrottleDevice = My USB Pedals
ThrottleAxis = 0
BrakeDevice = My USB Pedals
BrakeAxis = 1
InvertSteering = 0
InvertThrottle = 0
InvertBrake = 0
```

- `RotationDegrees` (default `900`) is the **total physical travel** set in the
  wheel driver. Dethrace does not change the driver setting. `SteeringLockDegrees`
  (default `540`) is the **total travel** over which the game goes from full
  left to full right. With `900/540`, ±270° reaches full in-game lock; with
  `1080/1080`, the game uses the entire physical range. Lower the lock setting
  for more response near center. Wheel steering is linear outside a small
  center dead zone and does not use the legacy joystick curve.
- Device names match exactly, including case. Omit `ThrottleDevice` or
  `BrakeDevice` to use `SteeringDevice`. If no device name is set, the legacy
  Driving Force GT name match is used. To distinguish identically named devices,
  use e.g. `BrakeDevice = index:2`. Indices can change across launches. An
  index-bound device must be connected at startup; after unplugging it, restart
  the game to rebind it. Unambiguous name bindings reconnect automatically.
- Axes that are omitted, set to `-1` or unavailable leave the original controls
  in place. There is no keyboard clutch. The keyboard handbrake remains available
  even with an axis assigned. Set `InvertThrottle` or `InvertBrake` to `1` if the reading is higher
  at rest than when pressed. Release the pedals once with the game in focus
  after connecting them or returning to the window.
- Optional raw calibration: `SteeringMin`, `SteeringMax`, `SteeringCenter`,
  `ThrottleMin`, `ThrottleMax`, `BrakeMin`, `BrakeMax`. Defaults are `-32768`
  and `32767` for the endpoints and `0` for center. Enter the lower raw value
  as `Min` and the higher raw value as `Max`, even for inverted inputs. Use
  measured endpoints if a pedal doesn't reach the default range. The optional
  controls use the same key pattern: `HandbrakeDevice`, `HandbrakeAxis`,
  `InvertHandbrake`, `HandbrakeMin`, `HandbrakeMax`, and the corresponding
  `ClutchDevice`, `ClutchAxis`, `InvertClutch`, `ClutchMin`, `ClutchMax`.
- An SDL2-bound pedal applies proportional service braking for the local car
  in single-player. Legacy controller bindings and multiplayer keep the original
  service-brake calculation.
- The handbrake axis progressively brakes the rear wheels in single-player.
  The clutch progressively disconnects the engine from the driven wheels;
  it is optional in sequential manual. Multiplayer keeps the stock handbrake
  (axis triggers at half travel) and does not simulate the clutch axis.

To discover axes, build the console utility with
`cmake --build <build-dir> --config Release --target dethrace_axes`. Keep the
same SDL2 runtime available as for the game (`SDL2.dll` beside the utility or
on `PATH` on Windows). Run `dethrace_axes` to list devices, then e.g.
`dethrace_axes 1` to see raw axes on device 1. Move one control at a time and
use `Ctrl+C` to exit. The utility does not change the configuration.

### Force feedback (experimental)

Add these keys to the **same** `[Wheel]` section to opt in:

```ini
FFBEnabled = 1
FFBGainPercent = 10
FFBInterpolationHz = 25
FFBMeter = 1
InvertFFB = 0
```

FFB uses the configured `SteeringDevice`, not the pedal devices. SDL2 must expose
`SDL_HAPTIC_CONSTANT` for that device; the console prints `Wheel FFB ready` on
success or a warning on failure. Steering and pedals still work without FFB.
**FFB gain** (`FFBGainPercent`, 0–200% in steps of 1%, default 10%) multiplies
road torque before it is limited to full scale. The response is linear; there
is no separate output gain or adjustable output cap. More gain brings on
clipping earlier. The bounded damper and soft lock retain their own strengths;
0% mutes all force. Start low, especially with direct-drive wheels.

If `FFBGainPercent` is absent, old settings migrate by multiplying
`FFBDriveGain` by `FFBGain` and dividing by 100. For example, 15% drive with
100% output becomes 15%. This preserves the road gain in the linear range,
not the old output cap or its attenuation of the damper. The menu saves only
`FFBGainPercent`. The old `FFBLinear` toggle is ignored.

**FFB interpolation** (`FFBInterpolationHz`) is selectable from 25 to 250 Hz
in steps of 25 Hz. The default 25 Hz passes road samples through directly and
retains the original device update cadence. Above 25 Hz, an SDL2 timer independent
of render FPS ramps the road output toward each new sample over one physics step
(normally 40 ms, with a 20 ms halfway point). This adds lag compared with direct
output. Raising an interpolated rate does not extend the ramp: going from 100 to
250 Hz reduces the command interval from 10 to 4 ms, without generating new tyre
samples or changing physics. Damping and soft lock are not interpolated and still
use live steering samples. These are nominal timer rates, not guaranteed rates
for USB transfers or the wheelbase motor.

`FFBMeter` (default `1`) displays an **F** bar above A/P/O during live driving.
The fill shows the magnitude of the SDL2 command, not measured N·m. A change
in colour indicates recent game-side clipping before the output gain, even
when the bar is not full. It does not indicate clipping inside the wheel
driver. Turn it off via **FFB meter** in Wheel Settings or set `FFBMeter = 0`.
Use `FFBGainPercent = 0` to check for `Wheel FFB ready` without playing any force.

FFB estimates steering-column
moment from front tyre forces, combining pneumatic and mechanical trail, caster
jacking, a scrub moment and a bounded steering damper. It retains yaw-response
cues inspired by [MAIRA Refactored](https://github.com/mherbold/MarvinsAIRARefactored/blob/7546caa955b1d16613f00a14bc43d0c9b53ae1ce/MarvinsAIRARefactored/Components/SteeringEffects.cs).
The geometry is approximate, the output is not calibrated in N·m, and there are
no synthetic curb impulses or road texture. The old `FFBModel` and
`FFBMairaColumn` keys are no longer needed and are ignored.

Weak forces are preserved without a separate low-slip gain. Front slip
lightens the wheel without an abrupt drop in pneumatic trail. The old `FFBSmoothGrip`, `FFBSmallSlipGain` and
`SoftLockDamping` keys are ignored and are not written by the menu.

Optional `FFBTelemetry = 1` writes `wheel-ffb.csv` in the preferences directory.
It records steering angle, estimated front and rear slip, yaw rate, front lateral
forces, steering-axis component estimates, and the normalized torque before
inversion. `pre_limit_torque` records the road signal before FFB gain and
limiting; it can exceed 1. The limited torque is after FFB gain.
`drive_gain` (the single FFB gain) and `ffb_response` are recorded in both logs. The damper is computed
later from physical wheel speed; the log records its scale, not the motor output.
The log also records `steering_raw` (SDL2, or `32768` if unavailable),
`steering_center` (saved calibration), `steering_input` (−65535 to 65535),
`steering_axis_active` and `steering_damage`. These distinguish an input offset
from the game temporarily overriding steering. SDL2 also writes `wheel-ffb-output.csv`
when the haptic device is active. It records the bounded road target
(`model_torque`), the output of the interpolator (`road_torque`), its nominal
`interpolation_hz`, damping, soft lock and signed constant-force command
(`command_level`, ±32767),
with events for effect updates, restarts, and stops. Join the two logs by
`game_ticks_ms`. The SDL2 log records commands, not physical motor torque.
Each file is replaced on the first sample of a new run; read or copy them after
exiting the game.

At low gain, drive a gentle corner and check that the force normally resists
turn-in, rather than pulling the wheel further into the corner. If the direction
is reversed, stop the test, set `InvertFFB = 1` and restart. This setting does not
change steering input direction. The game stops its effect when leaving the race,
opening a menu or replay, losing window focus, or disconnecting the wheel. A
centering spring set in the wheel's own driver can still act independently.

### Soft lock

```ini
; In the same [Wheel] section (requires enabled, working FFB)
SoftLock = 1
SoftLockGain = 12
SoftLockWallDegrees = 25
```

Soft lock is off by default. It uses the calibrated steering input and adds
resistance beyond `SteeringLockDegrees` when that value is below
`RotationDegrees`. For example, with `900/540` the resistance starts near ±270°.
This is a motor effect, not a hard stop or a change to the driver's rotation
setting. It works while driving, including while stopped after the countdown,
and stops under the same conditions as road FFB.

- `SoftLockGain` sets the stop's peak command independently of road feel.
  It is capped at 15% of the SDL2 command range (about 4915 out of 32767),
  not 15% of `FFBGainPercent` or a measurement at the motor. Road torque fades out
  across the overtravel, so the commands are not simply added at full strength.
  `FFBGainPercent = 0` still mutes both.
- `SoftLockWallDegrees` (1–90, default 25) is the overtravel over which the
  resistance ramps in. A larger number gives a more gradual stop.
- The stop **only resists motion farther past an edge**. It does not hold a
  stationary wheel or push it back after you ease off. A fixed velocity ramp
  makes slow movement lighter without adding drag inside the usable range.
  If the driver range and the in-game range are equal, the software stop cannot
  engage; a stop at the end of the range then comes from the wheel itself.

Start at low gain and do not deliberately set the wheel oscillating. Disable
`SoftLock` if the stop still behaves unexpectedly.

### In-game wheel settings (SDL2)

In **Options → Controls**, open the existing joystick/calibration button (the
second button in the bottom row). Use Up/Down to select a setting and Left/Right
to edit it. Select **Save and return** and press Enter to apply; Esc cancels.
The screen shows the currently applied steering, throttle and brake input. No
force is played in the menu.

Open **Axis bindings** to configure each axis independently. Center the steering
wheel and release the pedals and handbrake. Select **Steering**, **Throttle**,
**Brake**, **Handbrake** or **Clutch** and press Enter. Then turn the wheel
**right**, press the selected pedal, or pull the handbrake. The game
uses that movement to detect the device, axis and direction; Left/Right can flip
the direction and Delete clears the binding. Esc cancels a capture or goes back
to the previous page. Select **Save and return** on the Wheel Settings page to
apply changes. Release the pedals and handbrake again after saving.

With **Steering** selected, the screen also shows the raw SDL2 reading and the
saved center. If the two differ when the wheel is physically straight, hold it
straight and press **Home** to set the center without rebinding the axis. Then
use **Save and return**. If the raw reading itself drifts between runs, check
the wheel driver's calibration; the game does not automatically move the center.

Open **Button bindings** to assign buttons or individual D-pad directions to
stock gameplay actions (including pause, handbrake, horn, wheelspin, repair,
recovery, camera, map, replay, upgrades and network chat). Select an action,
press Enter, then press the device button. Del clears the binding; Esc goes
back or cancels capture. Select **Save and return** to apply. Keyboard bindings
remain in place, and gameplay bindings do not navigate menus or type in chat.
If an axis and a button are assigned to driving in the same direction, the
button takes priority while held. A button or D-pad direction can only be
assigned to one action.

The menu saves its settings and edited bindings to `wheel-settings.ini` beside
`dethrace.ini`. Saved values take precedence; untouched bindings still come
from `dethrace.ini`. A saved, assigned axis enables wheel input even if there
is no `[Wheel]` section in `dethrace.ini`. Delete `wheel-settings.ini` with the
game closed to revert to INI-only settings. The capture sets the center or
released position, but does not measure full travel; for custom endpoint
calibration use the raw-axis utility and INI settings. Capture uses an SDL2
name where possible, or an `index:` selector for ambiguous names; an index can
change across game launches.

## Car settings

Open **Options → Car settings** to toggle **Traction control** and choose a
transmission for your car in single-player. AI and multiplayer keep the original
handling. **Arcade auto** is the default and preserves the original automatic
shifts and pedal-operated reverse. The other modes start in neutral, and the
accelerator and brake keep their normal roles in reverse:

| Transmission | Shift down / up |
| --- | --- |
| **Realistic auto** | `R ↔ N ↔ D`; in `D`, the game shifts automatically and the original gear indicator shows the actual ratio (`1`, `2`, `3`, etc.). |
| **Sequential manual** | `R ↔ N ↔ 1 ↔ 2 ↔ …`; one shift per press. The clutch is optional. |

Use `[` to shift down and `]` to shift up, or assign **Gear up** and **Gear down**
in **Options → Controls → Joystick → Button bindings**. You can preselect on the
starting grid. Neutral works at speed, but selecting the opposite direction
is blocked while the car is still rolling faster than 1 m/s in the other direction.
Switching modes or recovering the car resets the selector to neutral.

**Save and return** writes `car-settings.ini` to the preferences directory.
It overrides the equivalent settings in `dethrace.ini`. The INI keys in `[Car]`
are `TractionControl` (0 or 1) and `TransmissionMode` (0 = Arcade, 1 = Realistic,
2 = Sequential). The original `[General]` keys below are also accepted.

## Example dethrace.ini file
```ini
[General]
; Enable original CD check
CdCheck = 0

; Enable original censorship check
GoreCheck = 0

; set to 0 to disable
FPSLimit = 60

; Full screen or window
Windowed = 1

; 3dfx mode (via OpenGL)
Emulate3DFX = 0

; Censored zombie/robots mode
BoringMode = 0

; Play cut scenes on startup and between races
Cutscenes = 0

; "hires" mode is 640x480, otherwise default 320x200
Hires = 1

; Only used in 'demo' mode. Default demo time out is 240s (4 mins)
DemoTimeout = 240

; Which directory in the [Games] section to run
DefaultGame = c1

; Original physics updates every 40ms, causing noticable camera juddering when cornering at slow speed
; Enabling this runs physics every frame, smoothing movement out
PhysicsPerFrame = 1

; Original traction control. Set to 0 to disable it for your car in single-player.
; Does not change tyre grip, AI cars or multiplayer handling.
TractionControl = 1

; 0 = Arcade auto, 1 = Realistic auto, 2 = Sequential manual (single-player only)
TransmissionMode = 0

[Games]
c1 = /opt/carma/c1
c1demo = /opt/carma/c1demo
sp = /opt/carma/splatpack

[Cheats]
EditMode = 0
FreezeTimer = 0
GameCompleted = 0

[Sound]
Enabled = 1
SoundOptionsScreen = 1
VolumeMultiplier = 1

[Network]
AdapterName = ""
```

## Order of precedence for game directory detection:
1. Directory pointed to by DefaultGame
2. First game in the list if at least 1 game dir is specified
3. `--dir` command line argument
4. Current working directory (if `DATA/GENERAL.TXT` exists)
5. `SDL_GetPrefPath` directory
