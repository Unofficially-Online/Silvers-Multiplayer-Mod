# Rotation import, Lua side: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/lua/rotation_win_lua.h`
(before the move `lockstep_rotation_win_lua.h`). Newest last.

## 2026-10-28: a capability of its own

The Euler import got its own Lua methods instead of a new field of the old portable configuration: the old
`portable_config` path never calls them, so an old configuration cannot arm the import by accident. Arming takes the
four exact texts of the capability header (mode, descriptor, snapshot, contract).

`portable_rotation_ready` is a pre-load grant: on the UI thread, configured, not stopped, in the boot before any step,
the Load not entered yet, the same game client and module as at configuration, both patches still ours.

The status row reads only DLL-owned state, never X4 memory, and after the stop it does not adopt a new UI thread or
grant control.

## 2026-10-28: the first-refusal rows

`portable_rotation_rejection(i)` prints the rejection record (rotation_rejection.h): row 0 the record itself, rows
1..n one copied read each (address, requested and copied bytes, the bytes as hex), row n+1 the completion. Only
DLL-owned copies are printed; no restore or identity getter runs at this boundary, and the rows are served only after
the stop with no tail or Load scope open.
