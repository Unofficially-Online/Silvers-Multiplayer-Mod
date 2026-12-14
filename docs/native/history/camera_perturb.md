# Camera perturb: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/camera_perturb.h`
(before the move `lockstep_camera_perturb.h`). Newest last.

## 2026-10-29: why only the field of view

The render parity-leak test needs one client to change what its camera draws, and nothing else. No view setter of
X4's Lua API is presentation-only:
- the view-mode setters (cockpit `0x9f9fe0`, external `0x9fa3f0`, floating `0x9fb120`, target `0x9faad0`, cinematic
  `0x9fb870`) post events, and all but the last create components (they take UniverseIDs and draw thread RNG);
- the holomap (AddHoloMap `0x22c270`) creates a component; SetSceneCameraActive posts events;
- SetFOVOption (`0x2a8440`) writes the options file on every call;
- SetFollowCameraBasePos moves the camera, and camera distance feeds Object attention (`0x6d20b0` through
  `U::Camera::GetOffset` `0x97a300`); it acts only in follow view (camera `+0x780`).

So the harness writes only the float that SetFOVOption writes: the player camera (g_Universe `0x3d198f8` `+0x3d0`)
field `+0x85c`, live in camera modes 0..2 and 4 (`+0x868`). Attention uses the camera's position, not its field of
view, and zone attention uses the player entity. The factors are 1, 0.7, 0.4, 0.7 by tick.

Nothing rewrites `+0x85c` every frame (its writers are the options, the display restore, camera setup, the radar and
cutscenes), so a value other than the one written means another writer: the harness fails closed. At the gate's end
the original value goes back by compare-and-swap, unless another writer replaced ours.

## 2026-12-02: one gate for both X4 builds

The pin of SetFOVOption's body is mapped to the hotfix build through the build table like every other pin.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
