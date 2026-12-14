# Own predict HUD: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/own_predict_hud.h`. Newest last.

## Why the HUD needs the displayed camera (9 Nov 2026)

The own-ship prediction (own_predict) draws this client's ship, and the cockpit camera on it, ahead of the simulation
by the input delay: in the render step (VBI slot 10) it swaps the ship's view-cache pose block to the displayed pose,
and the camera's view bank follows. The stock target system places its brackets, lead marks and icons in the UI step
(slot 6) through X4's screen projections (targetsystem.lua: GetUIElementScreenPosition,
GetUIElementRectangleScreenPosition, GetMessageScreenPosition, C.GetRelativeAimScreenPosition,
C.GetVelocityScreenPosition, C.GetComponentScreenPosition). Those read the same view caches and camera bank, which in
slot 6 still held the simulated pose. While the ship turned, every marker was placed for a camera a few degrees behind
the drawn one, and all of them slid off their targets together. A measurement found a target 10 to 39 px apart
between the two cameras at the test's yaw.

## How the display state is put in place for slot 6

- At the entry of UI::CUIController::Move (`ophud_enter`): the predicted ships' pose blocks and the camera bank as slot
  10 will draw them. This tick's prediction is made later, in the probe's frame, so the pose here is the previous
  tick's display advanced by one step (provisional).
- Around the probe's frame: gate.own_predict_hud(0) before it (the gate's modules must read the simulated state),
  gate.own_predict_hud(1) after it, with this tick's own display pose (exact).
- At the entry's return (`ophud_leave`): every pointer and bank entry back, as after slot 10.

On a presenting client (slots 2..N) the calls sit in pilot_present's `pres_ui_move`, around its presentation scope, in
the order slot 10 uses: the poses, the camera bank, then the scope. On a client without a presentation (slot 1) this
module takes the UI entry itself (UI::CUIController's XVbiHandler vtable 0x2bc07d0, slot 1 at 0x2bc07d8, original
0xb3bad0).

## Render-only frames: the mean offset

Render-only frames run no slot 6, so between two steps the markers stay where the step put them while the picture
moves on. The first form used the step's own pose; markers still lagged. So the poses here are the display's at the
mean offset slot 10 drew with during the last step (`opred_hud_offset`; with one render-only frame per step, a quarter
step). The markers are then off by at most half the spread of the frames' offsets, to both sides, not by a whole
step of camera motion in every render-only frame.

## Only inside a UI entry of ours

The scope opens (unforced) only inside a UI entry that closes it at its return. In a two-client test, client 2 opened
it from the probe before its presentation held the UI entry; nothing closed it, and slot 10's own swap then found a
nested scope and stopped the gate (stop 184). The forced form (argument 2) is the diagnostic's own scope, closed by
its caller.

## Safety

Nothing here is read by the simulation: these are the same swaps as slot 10's, under the same checks. A nested entry
or a failed restore stops the gate (184).
