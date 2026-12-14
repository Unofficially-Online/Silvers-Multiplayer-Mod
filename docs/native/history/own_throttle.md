# Own throttle: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/own_throttle.h`. Newest last. Display only,
this client's own slot only, every slot (1..N): nothing here writes X4's simulation memory, calls X4's simulation code
or draws RNG, and the simulation keeps the replayed records.

## What lagged

Every control reaches the simulation pilot_delay ticks after its capture (pilot_stock). The own ship is drawn where the
simulation will have it (own_predict), but the speed bar asks the simulation: Lua's GetPlayerSpeed (0xb0c0a0; ui/core/lua
'crosshair handling.lua' updateSpeedbar, the HUD of the presentation scope on a client k >= 2) answers, from the bank
and the ship as tick T left them:
- actual: the forward speed as a fraction (NavigationController::vfunc12 0xea6730: of the max forward speed, 1..2 the
  boost range, 2..3 the travel range, the reverse speed below 0);
- targeted: PlayerController::vfunc13 0xd8c650: 2 while the travel drive charges or runs (the drive's +0x340, a pending
  ship event 0x1fa), 1 while boosting, 0 after a full stop, else the desired throttle 0x2f4b760, which vfunc33 sets to
  the setpoint 0x2f4b75c under flight assist;
- m/s: the forward speed (0x6dd1d0), boosting (0x54ce90 on the drive), travel (as targeted's).
So the arrow, the number and the boost/travel colours came a delay behind the key, the speed a delay behind the drawn
ship. The drawn motion itself: own_predict's command model learns the smoothed throttle 0x2f4b764 from the held keys (a
held accelerate key is a ramp it fits), but a wheel step, a stop, full forward or a throttle axis move changes the
setpoint, which is no channel of that model, so the drawn ship answered those a delay late as well.

## What this does

From the simulation's S(T) and the own records not yet applied (this client's capture ring, and the record this
frame's dispatch is still building, so a key shows in the frame it is pressed):
- setpoint: stepped through every pending record with X4's rules (the ramp 0xd88fe0, the handlers 0xd870b0 / 0xd87f70
  / 0xd86c80, the key step in 0xd95180 at 0xd954e7): the stop action sets 0, full forward 1 while held and 0 at its
  release, a boost start 1, the throttle axis an absolute value, the wheel and the held accelerate / decelerate keys a
  step. A step that crosses zero stops at 0 and holds there 0.5 s while it keeps its direction (0x2f4b774 / 0x2f4b778;
  the hold constant at 0x2cbe7e8); the result is clamped to the bank's limits 0x2f4b768 / 0x2f4b76c.
- The step sizes are fitted from the authoritative ticks (recursive least squares): a key's step is k (r + (1-r) |s|)
  with r linear in the setpoint at its press (0x2f4b780), i.e. linear in [1, |m|, |s|, |m||s|] per direction; the
  wheel's linear in [1, |s|, s^2] per unit; the axis s = a x + b. A fit is used after four samples while its one-step
  error stays below a tenth of the step itself; an input no fit covers leaves the setpoint where it is (`partial`),
  which is what the screen showed before.
- targeted: 2 / 1 / the predicted setpoint at the end of T+d, as vfunc13 answers for the shown travel / boost /
  setpoint; the simulation's own answer where it is none of those (flight assist off with a strafe, match speed,
  autopilot, highway).
- vfunc33 sets desired from the setpoint between path_release's handlers and 0xd95180's key step: in a live test on
  release line 9 desired was a step behind in a key ramp. The order is learnt per session from the ramps
  (`othr_order`), so the simulation's own bar shows that setpoint a tick later still.
- boost, travel: each a level: the simulation's at T, then the intents of the window in order: a boost press and
  release (with the boost toggle option 0x38f52d7 a press toggles), the stop action ends a boost; the travel key 0x12f
  toggles. The window holds the pending records and the applied ones of the last G ticks. An applied intent stays shown
  until the simulation shows it (`confirmed`) or G ticks pass without (`refused`: a jammed drive, no boost energy).
  G = the slowest confirmation seen plus 2, 3..12 ticks (the travel key goes through md/modes.xml). After a refusal the
  channel shows no switch-on of its own until the simulation's state changes or 150 ticks pass, so a refused key shows
  for d + G ticks once and not again.
- speed: actual and m/s move by own_predict's displayed forward speed less the simulated one, in the direction the
  predicted setpoint moves or, at a steady one, the simulated ship accelerates (0 while it draws the simulated pose:
  travel speeds, after a reset; below 0.5 m/s the finite differences' noise; at rest its drift), the fraction by the
  slope of its segment fitted from the simulation's own answers: the number is the speed of the ship on the screen.
- motion: own_predict's command path (`opred_future`, own slot) takes the predicted smoothed throttle: the predicted
  setpoint smoothed at the bank's rates 0x31be67c / 0x31be680 per second (vfunc33 at 0xd98251), when every throttle
  input of its horizon is covered and this path's one-step error is no worse than its own model's for that channel. A
  wheel step or a stop then moves the drawn ship at once like a held key.
- Game time: the hold and the rates are seconds; a tick's game time is measured in the probe's frame (the thread's
  time, TLS +0x300, as hit_native reads it), the gate's tick length until two frames have been seen.

## The HUD's call goes through a hook

GetPlayerSpeed's entry jumps to `othr_speed_hook` (a near page: the prologue's 6 bytes and back), which runs it and
replaces its first five answers on the Lua stack. The probe's own Lua global would not do: the HUD's Anark scripts never
called it (a live test on release line 9 counted calls=0). Installed at the arm on the UI thread, out at the session's
end. Where the presentation answers another slot (client k outside its scope: the probe's own frame) the stock values
pass unchanged (`outside`).

## The speed number only inside a response

The response to an own throttle change is opened at a tick whose pending input moves the predicted setpoint (target =
the setpoint it predicts) and lasts while the simulated ship goes to the target's speed; the speed number leads only
inside it. A release check found why: at the end of a travel stop player 2's ship slowed down by itself with the
throttle steady at 1; own_predict drew it 25 m/s slower and on below the normal top speed, and the number read 137 at
162 m/s for 9 ticks (player 1 within 2%). own_predict's response model also drifts at rest (a live test on release
line 9: -1.6 m/s for a ship standing still). And on release line 15, in travel, the speed number pulsed although this
module had changed no answer in that cruise; so it never leads with the travel drive charging or running (simulated or
shown) and never from travel speeds. The m/s answer moves by whole numbers.

## Not covered

The boost energy bar (GetBoostEnergyPercentage, FFI), the activity colours (an event, GetPlayerActivity), the charge
sound, tint and messages of md/modes.xml, engine sounds and effects, the camera shake: those follow the simulation.

## The C test (presentation/render/tests/test_own_throttle.h)

The own ship's throttle, boost and travel drive at once (presentation/render/own_throttle.h) on fake engine
memory, for the own slot 1, 2 and 3: the bank in the canonical image (slot 1) or in the slot's store (2, 3),
the records through the real rings (applied ones in the staging ring, pending ones in the capture ring, this
frame's in pstk_build), the HUD's call with a truth's GetPlayerSpeed answers. The truth is the test's own:
X4's throttle rules as read from the 9.00 code (the key step k (r + (1-r)|s|) with r from the ramp base, the
wheel, full forward, stop, a boost that sets the setpoint to 1 and fails without energy, the hold at zero for
0.5 s, the smoothing at its rates), a travel drive that answers its key a tick later (md/modes.xml) unless
jammed. Checked: after the fits have learnt, the targeted speed the HUD shows at T is the truth's at T+d
(press, release, wheel, stop, full forward, through zero); a key shows in the frame it is pressed (before the
capture: pstk_build); boost and travel at once, confirmed, refused (shown d+G ticks at most, then not again
until the simulation changes); the speed moved by own_predict's displayed forward speed; the motion path
own_predict's command model takes; the stock answers outside the own slot's presentation; arming refusals;
worst-case widths.
