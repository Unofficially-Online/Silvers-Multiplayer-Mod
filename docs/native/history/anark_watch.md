# Anark watch: history

Why the Anark watch was made and what X4 does in the loops it times. The module:
`src/native/engine/diagnostics/watches/anark_watch.h`. Newest last.

## The UI step's two Anark loops (X4 9.00)

Both run once a step inside the UI step (slot 6, `UI::CUIController::Move`, on the MoveWorker):
- The gameface (`CXAnarkController +0x10`) walks its presentation players (`+0x50`, count `+0x60`) and calls slot 1 of
  each: `0x138f2c0` in the vtable `0x2ca2980`, the presentation's own update. Its tree walk is `0x1399c40`.
- The scene manager (gameface `+0x5b8`) walks its scenes (`+0x28`, count `+0x38`) and calls slot 5 of each
  (`UI::XAnark::AnarkScene`, vtable `0x2bc0e10`, slot 5 `0x13aa510`): the dirty elements go into the scene's nodes,
  then a walk over the active nodes (slot 12, `0xaf8760`).

A scene's presentation is at scene `+0x8`, and a presentation's file path at its `+0x8`, as
`ui/core/presentations/monitors/monitors.bgf`. A presentation player's path is found among its first pointers, or one
level below them.

## Why it was made (7 Dec 2026)

Once player 1 docked at a wharf, X4's UI step grew by 5.3-5.7 ms on every client, also on one whose player was in
another cluster, and all of it was Anark scene updates. The watch named the cost:
- With nothing on screen but the HUD the UI costs 2.2-2.7 ms a step: X4's Lua widget presentation 1.1-1.5, the target
  system 0.3-1.0, the crosshair and monitors 0.2 each.
- Every shown frame of X4's widget system (a menu, a help box, our chat box) turns on the widget scene: 4.7-5.0 ms a
  step more on that client, whatever the frame holds. The map costs 7.7 ms.
- A frame shown on one client costs the other nothing. The cost is once per step, not per drawn frame.
- Docking was not the cause. A tutorial hint about being near a wharf showed on every client because nobody owned it,
  and it stayed up on a client whose player had no reason to close it.

The fix (7 Dec) showed help per player and made our chat box quieter. docs/WHARF-PERFORMANCE.md has the figures; the
perfchat action test (tools/dev/action_tests.py) measures shown frames with this watch.
