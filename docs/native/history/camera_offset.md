# Camera offset: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/camera_offset.h`
(before the move `lockstep_camera_offset.h`). Newest last.

## 2026-10-29: a camera moved without X4's view API

The camera A/B test of the view point work needs one client's camera somewhere else, and nothing else changed. No view
API of X4 is used: they post events and create components.

Where a camera's position comes from: Camera::GetOffset `0x97a300` ends, in every camera mode, by applying the camera's
local PosRot to the anchor transform: position += rows(anchor) * local position (`0x97a5a8..0x97a658`). The player camera
is g_Universe (`0x3d198f8`) `+0x3d0`; its local PosRot is the position `+0x590` and the rows `+0x5a0..+0x5c0`. GetOffset
reads the anchor `+0x770`, the attached object `+0x778` and the mode `+0x868`; then rows `+0x5b0` / `+0x5c0` / `+0x5a0`
and the position `+0x590`, and adds the result to the output position.

Who writes that local PosRot:
- camera creation and reset (`0x71a560`, Player::vfunc540 `0x706d00`);
- the re-expression on a player transfer (Player::vfunc114 `0x703f40`);
- every frame, the player camera's control update: U::UniverseFrameUpdate (slot 3, after the universe tree update)
  calls `0x9fd870`, which runs `0x97fe50` on g_Universe+0x3d0 with the game and real time elapsed since its last run
  (smoothing, head tracking, look input).

The control step is skipped while its last-run game time `+0x838` holds the constructor's "not started" value -1.0
(`0x97ff07`: -0.9999 >= +0x838; the constructor stores -1.0 into `+0x838` and `+0x840` at `0x9793c0`). The skip path only
stores the times again: the TLS game time into `+0x838` and the real time into `+0x840` (`0x9822ba`, `0x9822c1`).

So the harness, every admitted tick in slot 6 on the named client:
- the first call adds (x, y, z) metres, in the anchor's frame, to the local position (one 16-byte compare-and-swap, the
  fourth float kept);
- every call then puts -1.0 back into `+0x838`, so the next control update skips and the written value is held. This
  is presentation only: on that client the camera still follows its anchor but ignores look input and smoothing.

Later calls check that the camera object and the written value are unchanged and fail closed otherwise (a view change,
a reset, a player transfer): the gate stops with reason 98. Everything that reads the camera through GetOffset sees
the moved camera: the simulation of the next frame's slot 3 (before the control update), the mass traffic pass and the
render. That is every simulation input that still depends on the camera: attention without native_gate_view_points,
the cadences without their fixes, mass traffic. The original value is restored at the stop when ours is still in
place; the control update then resumes by itself.

The pins: GetOffset from its entry to its jump table (`0x3be` bytes; the anchor `+0x770` / `+0x778`, the mode `+0x868`,
the local PosRot application), the control update `0x97fe50` from its entry through the `+0x838` / `+0x840` test
(`0x136` bytes), and its time store at `0x9822a0` (`0x2c` bytes).

## 2026-12-02: one gate for both X4 builds

The pins are mapped to the hotfix build through the build table like every other pin.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
