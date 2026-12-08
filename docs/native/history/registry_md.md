# Registry MD: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/registry_md.h` (before the move `lockstep_registry_md.h`).

## 2026-10-27: the evaluated MD event boundary

The construction fixture's MD script raises Lua events named `X4LAN_NativeConstruction.Boundary` (payload: the
phase, 1..8), `.Builder`, `.Station` and `.Storage` (payload non-zero). X4 delivers them through
Scripts::RaiseLuaEventAction::Execute (`0xc20810`, pinned 884 bytes) to UI::LuaEventSink_RaiseNumber (`0xb3b090`,
pinned 162 bytes). Hooking the sink's entry sees the event after X4 evaluated it: no expression is re-evaluated, and no
engine helper, registry preparation, seed or object mutation happens here. The Boundary event must come from the
call returning to `0xc2095a`, the other three from `0xc208cd`.

The event name is borrowed: it is copied only while the native call owns it. Names outside the
`X4LAN_NativeConstruction.` namespace are not copied at all; unknown names inside it are kept as explicit evidence
(as hex when not plain).

Each event is noted twice, before and after X4's original (edge 0 and 1, paired by order), with the reserved ship that
was pending (exactly one must be), the thread (UI or main), the view selector and game time of the thread's TLS record
(`+0x314`, `+0x300`), the sink's target (the sink's vtable `+0x1f0`, as an RVA) and a ready byte (`0x38f0a52`) that
is sampled outside the native lock and is NOT the branch X4 takes.

## 2026-10-27: restoration without waiting

Capture admission is serialised with restoration under the module's own lock, without waiting for an original engine
call to finish: open calls are counted, and the count still open at the restore is kept. The thunk storage stays
alive after the restore for calls still inside it.

## 2026-10-27: the shared thunks sealed first

The hook's thunk slot must be ready (sealed) before the entry word is swapped, like every hook sharing the thunk page.

## 2026-10-27: the creation trace's tick

The MD order counter also orders the pending updates and AI notes of the registry, and each event is forwarded to the
creation trace with the deferred MD execution tick.

## 2026-12-02: one gate for both X4 builds

The entry, the ready byte and the swaps go through the build table (`X4P`).
