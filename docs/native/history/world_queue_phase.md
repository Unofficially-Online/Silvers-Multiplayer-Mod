# World queue phase: history

What was found, and why the code is the way it is. Module: `src/native/engine/diagnostics/world_trace/world_queue_phase.h`
(before the move `lockstep_world_queue_phase.h`). Newest last.

## 2026-10-27: a raw pre-admission context, not a Load bracket

The load-time provenance traces needed to know whether a call ran while the snapshot loaded, before the first
admitted step. No X4 function brackets Load for us, so the module reads raw indicators instead and never takes an
engine lock or calls a getter:
- the VBI handler table (`g_VbiTable` `0x6cf1570`) and its loading flag `+0x130` (the loading bank runs);
- `appStateFlags` (`0x6adf9fc`), bit 1 = synchronous loading (FrameTick runs the loading bank on the main thread);
- the thread's TLS block: game time `+0x300`, view `+0x314`;
- the global game and real clocks (`0x6b60e38`, `0x6b60e40`) and the last save's playtime (`0x3d19790`), which
  LoadUniverse feeds to `TimerBase::SetGameTime`.
Each sample is read twice and must be equal (status 3 otherwise). Loading flags above 1 or a clock that is not
finite are refused (status 4). Status 2 is an unreadable field.

The pins cover FrameTick (`0xfa2d70`, 2127 bytes), EnterLoadingMode (`0xac2a50`), LeaveLoadingMode (`0xac2c70`),
GameClass::Load (`0x9ee7a0`), `TimerBase::SetGameTime` (`0x14b8dc0`) and `SyncThreadGameTime` (`0x14b8e20`).
FrameTick carries the gate's own fixed-step patch: a two-byte branch at `0xfa3302` (`74 08` replaced by `66 90`).
The pin rebuilds the original word in a local copy when the gate's patch is installed, and accepts no other
replacement.

## 2026-12-02: one gate for both X4 builds

Every address goes through the build table, so the hotfix build reads the same fields.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
