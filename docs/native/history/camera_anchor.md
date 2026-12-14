# Camera anchor: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/camera_anchor.h`
(before the move `lockstep_camera_anchor.h`). Newest last. The in-game test names of the time are left out; "the first
test" etc. are the harness's own camera tests of that day.

## 2026-10-29: the player camera follows another slot's ship

The missing piece for players in different sectors: the player object (g_Universe `+0x230`) is slot 1's ship on every
client, and the stock external view (SetPlayerCameraTargetView `0x1b9230` -> `0x9faad0`) refuses a target outside the
player object's class-0x58 sector (`0x9fa960`).

Every admitted tick, in slot 6 on the named client after the view points latch, the player camera's anchor pair
(`+0x770` anchor, `+0x778`; one 16-byte compare-and-swap, as the stand-in cameras set them) becomes the latched view
point of that slot, and the camera's control update is paused as for native_gate_camera_offset (`+0x838` = -1.0: no
look input or smoothing). The camera keeps its mode `+0x868` and its local PosRot, so it sits where it sat behind slot
1's ship, now behind slot 2's. Later calls check the camera object and the written pair and fail closed otherwise (stop
reason 138). It excludes native_gate_camera_offset and native_gate_pilot_camera_follow (the stock target view, which
also writes the anchor). A replaced view point (another ship in the slot) is retargeted by compare-and-swap. The stop
puts the original pair back when ours is still there.

### Chase view (back, up metres; default 40, 10; both 0 keep the camera's own local PosRot)

The first test kept the cockpit offset of slot 1's ship, so client 2 looked out of slot 2's hull from inside. With a
chase view the first call also writes the local PosRot (`+0x590` translation x, y, z with w kept; rows `+0x5a0`,
`+0x5b0`, `+0x5c0`, each row's fourth float kept): identity rows and the translation (0, up, -back) in the anchor's
frame. Camera::GetOffset applies it to the anchor transform in every mode (see camera_offset). It is written by one
16-byte compare-and-swap per block; the held control update leaves it alone; later calls verify it (fail closed:
overwritten), and the stop puts the original back before the anchor pair.

### The render eye is the view bank, and the mode picks the bank's base

In the second test the eye did not move (client 2 still saw the same lit interior). The render eye is the camera's view
bank entry for the anchor's zone: Camera slot 3 `0x983160` picks the anchor's class-0x6d zone (`0x4873e0`), and
`0x9835a0` reads `0x979ef0` for it; UniverseFrameUpdate refills the banks every frame (`0x9fe573` -> `0x979ce0` ->
`0x9799f0`: GetOffset relative to the anchor and to each ancestor). GetOffset's base depends on the mode `+0x868` (its
jump table `0x97a6c0`):
- modes 1 and 6: the anchor (`+0x770`);
- mode 0: the anchor plus the camera controller's (`+0x20`) transform, for the player camera;
- modes 2..5: the class-0x57 (Space: zone, sector, cluster) ancestor of `+0x778`, so with a ship there the base is the
  ship's zone and the eye sits at that zone's origin plus the local PosRot, whatever the anchor is.
Mode 0 with a ship anchor (client 2's camera was in mode 0) ends at the anchor's origin without the local PosRot when
`0x9fc670` / `0xd7d2e0` say the player is in its cockpit (`0x97a459`), that is inside the followed ship: the "interior"
of the first two tests.

The third test set mode 1 on the camera and failed closed at tick 22: U::Player's Move `0x7113e0` checks a camera in a
mode other than 0 every frame (`0x713037`: the anchor must pass `0x9fa960`, the target-view rule: the player's own ship
or something in the player object's sector) and otherwise resets it (`0x9f9fe0` -> SetMode `0x97cb80`, which posts
PlayerCameraModeChangedEvent to the player object, and SetAnchor `0x97de40`); slot 2's ship had left the player's sector
with its start warp. That reset runs in the simulation, on one client.

So the camera keeps its own mode and only the bank refill sees mode 1: the per-camera refill call `0x9fe573` in
UniverseFrameUpdate goes through a jump stub to the gate's refill, which for our camera (anchor pair ours) sets mode 1
by compare-and-swap for the duration of X4's call and puts the prior mode back by compare-and-swap. Everything else that
reads the camera's mode (Player Move, direct GetOffset callers, the render's scene choice: modes 0 and 1 both take the
anchor's zone) sees the engine's mode. The call is pinned (`0x979ce0`, `0x9799f0`, the camera-list loop at `0x9fe55a`)
and patched by compare-and-swap of its rel32 (one aligned 16-byte block) at the first chase call, in slot 6 with the
MoveWorker parked; every call checks it; the stop puts it back (the stub page is never freed). It refuses (pins) unless
the mode table still bases mode 1 on the anchor (`0x97a36e`).

### Engine rewrites and replaced cameras

A reset at a warp: when the anchor pair or the local PosRot no longer hold our values, but the pair names two
components (vtables in the image) and the mode is 0..6, the engine moved the camera: those values become the ones the
stop restores, and ours are written again by compare-and-swap (resets=, reset_tick=, reset_key=). A replaced player
camera object is the same case: the old camera gets its values back by compare-and-swap where ours are still there, and
the new one is followed from then on. At most 30 resets per 600 ticks (a long session sees view changes); anything else,
or more resets in one window, fails closed.

### Play

The fourth test passed (slot 2's ship from behind, no difference in the world). The probe's 'own' binding follows the
local pilot slot's ship on every client whose slot is not 1 (slot 1's ship is the player object; its client keeps the
native camera). The followed ship may change sector (gate, highway, warp, as the start warp at tick 22): the anchor is
the ship, so the camera, its render zone (Camera slot 3) and the bank refill follow it. The simulation's readers of the
camera are routed (view points, region-camera groups, camera context) or were found clean by the census in the tests.
When the slot has no ship (destroyed, between ships, not latched) the camera is parked: the engine's pair goes back by
compare-and-swap, so it never points at a ship that may be gone (parks=, stage=parked); when the slot has a ship again,
ours are written over the engine's pair (stage=resumed).

### Orbit (free look, presentation only, off unless orbit=true)

While this X4 window is in the foreground (two clients on one PC must not share a keyboard), a key map turns the chase
rig around the ship: yaw left and right, pitch up and down (90 degrees a second: 1.5 degrees a tick; pitch within +-80),
zoom in and out (x1.02 a tick, 0.25..20 times), reset to the plain chase. Each step needs the map's modifier (none, or
one held virtual key). The default map: X4's default bindings (libraries/inputmap.xml and the WASD profile) bind every
unmodified letter and the numeric keypad (2/4/6/8 camera, 5 camera reset, 0 camera mode, +/- camera zoom; the arrows
steer; left Alt is the compass menu); Ctrl+I/J/K/L/U/O/P are unbound, so: Ctrl+J/L yaw, Ctrl+I/K pitch, Ctrl+U/O zoom
in/out, Ctrl+P reset. The probe can set another map by names ('numpad' is the earlier 4/6/8/2, +/-, 5; it shares keys
with X4's own camera actions). A key counts when it is held at the tick or was pressed since the last tick
(GetAsyncKeyState's low bit), so a scripted tap moves one step. Status: input=foreground,modifier,mask (02 yaw left, 04
yaw right, 08 pitch up, 10 pitch down, 20 zoom in, 40 zoom out, 80 reset; recorded in the foreground only), taps= (keys
seen only by the low bit), last_move=.

The rig is a rotation R = Ry(yaw) Rx(pitch) of the chase pose: the eye R (0, up s, -back s) and the rows R e0, R e1,
R e2 (GetOffset reads the local rows as the camera's axes in the anchor's frame), so the ship keeps its place on the
screen; yaw = pitch = 0 and s = 1 is the chase view itself. A changed pose is written by the same per-block
compare-and-swap from our last value (an engine rewrite in between is a reset as before).

### What still sees the moved camera

Presentation only, but X4 code that still reads the player camera sees another place on that client. The simulation
readers routed by the region-camera groups (region, fields, traffic, effects, highway, scenes) read the stand-ins
instead. Unrouted readers of the camera's anchor include the highway ship and scene controllers (callers of
`0x9f9da0`), `0xe33b1a` (`0x9fcad0`), and the camera-distance helpers' remaining callers (ShipExtraSmall::vfunc876,
Bullet::UpdateFlight, NavigationController slot 33, AsteroidMovementController, `0x70c711`, `0x73f6a3`, `0x8c2f75`,
`0x8c3027`, `0x97a79d`): a census with this harness names the ones that matter (the first test: SetParent's camera
context test, routed by native_gate_camera_context). In the first test the renderer drew geometry at slot 2's ship,
from inside its hull.

### The eye readout

eye= in the status is the camera's translation relative to the followed ship in the published view bank, as `0x979ef0`
reads it: g_ComponentViewCacheIndex (`0x38f4eb4`) picks bank 0 or 1 at camera `+0x40 + index * 0x2b0`; entries {key,
translation, rows} of 0x50 bytes, inline in the bank when its capacity (`+0x280`) is 8, else through a pointer; the count
at `+0x290`. Expected 0, up, -back.

## 2026-11-01: excluded from the session defaults

X4's own camera presents each slot instead (pilot_present), so the session defaults exclude this switch. The soak
profile still sets 'own'; the play tools drop it.

## 2026-12-02: one gate for both X4 builds

The pins are mapped to the hotfix build through the build table. The mode table holds image-relative dwords of the
running build, so its entry for mode 1 is mapped back to 9.00 (`x4_rva900`) before it is compared with `0x97a36e`.

## 2026-12-04: the slot's ship by its slot

A pilot slot nobody is at is no view point any more (native_gate_view_present), so the latched list is no longer
indexed by slot: the followed ship is found by its slot (`view_index_of_slot`).

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
