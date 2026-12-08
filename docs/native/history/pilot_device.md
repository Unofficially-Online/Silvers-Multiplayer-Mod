# Pilot device: history

What was found, and why the code is the way it is. The module: `src/native/engine/players/input/pilot_device.h`.
Newest last.

## 29 Oct: device records while X4's controls are parked

For the piloting prototype the local pilot record had to come from somewhere while X4's own player controls were
parked: DeactivatePlayerControls removes the flight input contexts, so the processed input channels read zero. This
sampler reads the operating system's device state only, at the existing capture point (gate.pilot_capture, UI thread,
once per admitted tick). No hook, no X4 call, no X4 write:
- keyboard and mouse: GetAsyncKeyState, GetCursorPos / ScreenToClient / GetClientRect, only while this process owns
  the foreground window (GetForegroundWindow and GetWindowThreadProcessId name this process), so two X4 windows on one
  PC never react to the same keys;
- gamepad: XInputGetState from xinput1_4.dll (xinput9_1_0.dll as fallback), loaded with LoadLibraryW and
  GetProcAddress; an absent library leaves the pad off. The pad is read regardless of focus, so one person can fly with
  keyboard and mouse in one window while another uses a pad in the other.

The user32 entry points are resolved at configuration time too, so the gate DLL keeps its link line. The sample is
quantised into the record v1 channels exactly once per capture tick (`pilot_device_map`, a pure function); the throttle
setpoint and the mouse steering toggle are capture-side state. Every client decodes the same integers; nothing else
leaves the module.

### Bindings

Fixed bindings follow X4's default input map (libraries/inputmap.xml) where it has one:
- A / D strafe left and right, W / S strafe up and down, X / Z accelerate and decelerate (a ramp of the throttle
  setpoint), Backspace stop (setpoint 0), Q / E roll left and right, arrows Left and Right yaw, arrow Down steers up
  and arrow Up steers down, Tab boost, Space fires the primary weapons (not with Shift or Ctrl), Shift+Space toggles
  mouse steering.
- Holding the left mouse button steers by the cursor's offset from the client-area centre: the radius is half the
  smaller client side, with a 10 % radial dead zone (X4's inputmap "deadzone" 10) and linear beyond.
- Pad: the left stick strafes, the right stick yaws and pitches (stick up is nose up), the left trigger is an absolute
  forward throttle while pressed, LB full reverse while held, L3 boost, the right trigger fires the primary weapons.
- Not in X4's default pad map: with RB held the left stick rolls instead of strafing, D-pad up and down ramp the
  throttle setpoint, R3 stops (setpoint 0). X4's default pad has no roll and no stop. RB (fire secondary) and R3 (loot
  magnet) are flight actions in X4, presumably inert while its controls are parked; D-pad up and down are also X4's
  target lock and next target actions. Face buttons, Start, Back and D-pad left and right (X4's UI, target and weapon
  group actions) are not used.

The sign convention is assumed (hence the invert mask): +x right, +y up, +yaw nose right, +pitch nose down, +roll left
(right wing up). Flight assist is always set; travel mode is never set.

## 30 Oct: tick rates

The throttle ramp is one second from 0 to full at any tick rate (native_gate_tick_hz).

## Since then

Sessions capture each client's own slot from X4's own input (stock capture, pilot_stock), which has no device
sampler: the session defaults set native_gate_pilot_device to false for every client, and stock piloting refuses a
capturing client that has a device armed. The module stays for the prototype's tests.
