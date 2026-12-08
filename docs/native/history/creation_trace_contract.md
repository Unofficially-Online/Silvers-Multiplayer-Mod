# Creation trace contract: history

Why the hooked calls are described the way they are. The module: `diagnostics/traces/creation_trace_contract.h`
(old `lockstep_creation_trace_contract.h`). The trace itself: `docs/native/history/creation_trace.md`.

## An exact contract for nine calls (27 Oct 2026)

The construction observer needed to see X4's ship creation without changing it. Its contract was pinned in one header
that installs nothing, seeds no random state, takes no reference on an X4 object and enrolls no actor. The Windows x64
argument positions were checked against the caller and the callee of each call. Pointer arguments stay `uintptr_t`, so
the forwarding wrappers never dereference a reference they only borrow. Narrow flags keep X4's own widths.

The nine hooked calls (9.00 RVAs):

- generate: the entry `0xc841b0` (`U::ShipGenerator::Generate`), 5 bytes to thunk 3072; caller `0xba1b8b` in
  `CreateShipAction::Execute`.
- initialize: the entry `0xc82060` (InitializeShip), 5 bytes to thunk 3136; caller `0xc84531` in Generate.
- pilot: the entry `0xc7d4c0` (the pilot creation), 5 bytes to thunk 3200; caller `0xc8224f` in InitializeShip.
- navigation: the entry `0xea8cf0` (the NavigationController create), 7 bytes to thunk 3264; caller `0xea4b5e` in the
  lazy navigation setup `0xea4a00`.
- agent: the entry `0xe85360` (the Agent constructor), 5 bytes to thunk 3328; caller `0xeac5ff` in CreateAgent
  `0xeac530`.
- setter: the entry `0x745e00` (the movement-controller setter), 5 bytes to thunk 3392; caller `0x6cd8be` in the
  SpaceSuit slot-829 setter.
- random: the entry `0x14ddc90` (`Random::FloatState`), 9 bytes to thunk 3456; several callers.
- event query: the call at `+9` of the word `0xea9060`, to `U::EventSource_SendEventImmediate 0x99a210`; returns
  to `0xea906e`.
- post: the call at `+5` of the word `0xea9100`, to `U::EventSource::PostEvent 0x99a3f0`; returns to `0xea910a`.

The callers are return addresses; the hooks check them on every call.

The navigation call's fourth argument is never read, but it occupies R9 before the fifth and sixth (stack) flags. The
complete pinned PostEvent body consumes no fifth stack argument.

## Pins and observed callers (27-28 Oct 2026)

Besides the hooked functions, the whole bodies of every function seen calling the setter or a draw inside the
construction are pinned: the loadout code of `U::Defensible` (`0x4fdfe0`, `0x5012f0`, `0x505fb0`), the ship
generator's loadout `0x50e4a0`, the slot-829 movement setters `0x51b710` and `0x6cd8b0`, an NPC's animation stamp
`0x6bd830`, the entity setup `0x6c65c0`, the Positional setters `0x745700` and `0x746980`, and
`Random::WithDistribution 0x14ddd10`. That helper is formed by several PE unwind ranges, so its pin covers its
branches and its return. A 4-byte pin at `0x2cbe008` holds FloatState's scale, 2^-32.

Every call instruction of an observed caller is checked again on each captured call. An indirect site (a `call rbp`
or a `call [rax+0x19e8]`) is admitted only because its whole enclosing body is pinned; reaching our exact entry
wrapper then names the real callee.

## Patch rules

Only aligned native words are swapped. A call patch keeps every byte but its rel32. FloatState's prefix changes RSP
and XMM6, so its thunk has a reviewed prefix-only unwind recipe; its 64-byte slot keeps offset 48 for 12 bytes of
unwind data.

## The observed callers join the contract (28 Oct 2026)

When the constructor scope and the lazy navigation setup were split into separate scopes, the draws and setter calls
seen inside the construction were added: the FloatState scale, the enclosing bodies listed above, and the table of
their call sites with original bytes.
