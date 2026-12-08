# Cutscene ready: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/cutscene_ready.h`
(before the move `lockstep_cutscene_ready.h`). Newest last.

## 2026-10-30: the ready event on the game clock

Found: NPC_UseCases.OnCutsceneReady (event_cutscene_ready, a comm monitor's talking head) ran at tick 1623 on client 1
and at tick 1610 on client 2. The use case's next steps, its cue instances and their runtime IDs followed apart.

What X4 does: it posts U::CutsceneReadyEvent once per cutscene (flag `+0x4ee`) in `0x10d7a40`, called from the cutscene
camera's update (Cutscenes::ShotCamera::vfunc2 `0x10d7f60`, CameraAnimated::vfunc2 `0x10e22f0`). It posts when the
render target is set (`+0x880` of its entry), the shown object is loaded at level 6 (component vfunc `+0x1360`) and its
children pass `0x380d20`; or else when the shot's own time (`+0xc8`) is past 2.0 s. All of that is each client's asset
streaming.

The fix:
- X4's own post never runs: the `jne` after the `+0x4ee` test at `0x10d7a82` (`0f 85`) becomes `90 e9` (nop, then a jmp
  with the same rel32 from the same next address): always "already posted".
- The gate posts the same event itself, through X4's own allocation (SMem::Allocate `0x14b7140`, 0x48 bytes, alignment
  0x10), string copy (`0xd2310`) and deferred post (EventSource::PostEventDeferred `0x99a720`). The fields are those
  `0x10d7a40` writes: the vtable `0x2c6d7e0`, a zeroed header to `+0x18`, the cutscene's key string (`+0x480`) copied to
  `+0x18`, its id (`+0x8`) at `+0x38` and its `+0x68` at `+0x40`. Then it sets `+0x4ee` as X4 does.
- Which cutscenes: every one in the cutscene manager's active list (`[0x3d19900] + 0x30`; a std::list: node `+0` next,
  node `+0x10` the cutscene), 2.0 s of game time after the first pass that sees it there (2.0 s is X4's own fallback in
  `0x10d7a40`).
- The active list is simulation state (the manager's frame update `0x10f1930`, called from UniverseFrameUpdate at
  `0x9fe413`), so first sight and the post fall on the same tick on every client. The pass runs in path_release, on the
  frame thread before the pathing pass, so it needs serial pathing.
- A cutscene that natively had no camera update now gets a ready event as well (the same on every client).
- A cutscene that leaves the list before its deadline is dropped (counted), never posted.

Pins, checked before arming: `0x10d7a40` whole with the site as X4 has it (`0x461` bytes), the manager's frame update
(its list at `+0x30`, `0x11b` bytes), PostEventDeferred (`0xed` bytes), the string copy (`0x9b` bytes), and the event
vtable's slot 1 being U::CutsceneReadyEvent::GetType `0x10d1090`. Every pass checks the site still holds the patch; a
site changed by someone else stops the gate.

The stop reason was first 170; it became 178 the same day, because ui_lazy already used 170.

## 2026-12-02: one gate for both X4 builds

The pins and the site are mapped to the hotfix build through the build table like every other pin.
