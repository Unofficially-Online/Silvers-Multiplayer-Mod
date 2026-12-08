# Present RNG: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/random/present_rng.h` (before the move `lockstep_present_rng.h`). Report:
docs/PLAYTEST.md, "Big battles: medium and large ships keyed". Newest last.

## 27 Nov: extra draws inside a keyed ship scope

With medium and large ships keyed (native_gate_actor_rng_ml, ship.h), in a large observed battle player 2's destroyer
(a ShipLarge, now in a keyed ship scope) drew 1, 2, 2 and 12 times more on client 2 at four ticks a few apart (the
scope's ACTOR_RNG_ROW; the scope counts and keysets equal), the same in every run; another battle likewise. The
ship-scope draw watch on the destroyer named both drawers, inside the destroyer's Move on client 2 only:

- SpawnEffect `0xd73e00` (FloatState and the inlined PCG of its placement, `0xd70fe0`, `0xd71340`) from a hull hit's
  effect (HullDamagedEvent -> Defensible::vfunc150 `0x4cea10`, the call at `0x4cf07d`). Whether an effect is spawned
  depends on the client: its own effect manager's budget and timers (manager `+0x8a4d8` against the thread's time,
  `+0x6990`) and its camera's cull (`determinism/attention/region_camera.h`, `0xd723e8`);
- the player's combat check `0x70d280` (AttackedComponentEvent -> Object::vfunc126 `0x6d0b80`, the call at `0x6d0c4f`,
  on the universe player, this client's own player, for an attacker it owns: player 2's destroyer on client 2) and its
  weighted pick `0x7a1300` (Random::I32 at `0x14ddf70`).

Both are this client's presentation, and a draw one client makes alone inside a keyed scope moves every later draw of
that scope in the tick. Their entries are hooked (each first instruction or two on a trampoline, a jump at the entry):
on the simulation's thread in an admitted frame the call runs with the thread's word (TLS `+0x318`) set to its own
word and the caller's word put back afterwards, also when an exception unwinds, so neither consumes a simulation draw.

The combat check's word comes from this module's call counter (music, this client's own). An effect's word was first
private too; but an effect's draws also decide when its EffectObject is made and takes a runtime ID, and a per-client
word parted the digest's runtime ID part. So the same day an effect's word became its call's, the same on every client
that makes the call: (tick, the call's return address, the effect's owner's portable key, the call's ordinal among
that site's and owner's calls in the tick). A call one client makes alone moves only later calls of the same site and
owner in that tick. An effect made in one of the client's own scopes (the render pass, a view call, the UI) keeps the
word it found (the render pass keeps its own word, render_rng split). Other threads and boot frames pass through as
they are. A/B modes ('effect', 'combat', 'hooks': hooked, no swap) and trace rows of every effect call in a tick
window followed for the investigation.

The rows: kind 0 (always) is a swapped effect call on the simulation's thread that took runtime IDs: the tick, site,
owner, ordinal and the IDs by route (shared: the session's list, the same on every client; local: a client's own UI
or view list), with the first shared ID. Two clients' rows show whether an effect one client makes alone takes a
shared ID. Kind 1 (the ticks of `gate.present_rng_trace(first, last)`) is every effect call on the simulation's
thread in an admitted frame, swapped or not, with its scope (`view_ui_scope`), the low 32 bits of the word it found
(the simulation's or the scope's, the same on every client while they agree) and the draws it made.

The page holds per entry a stub (`+0x20*i`, a jump to the handler) and a trampoline (`+0x40 + 0x40*i`: the entry's
first bytes, then `jmp [rip]` back to entry + head). Status PRESENT_RNG: calls, drew and draws per entry, off-thread
calls.

Pins: the first 0x40 bytes of both functions (no other module patches them), the entries as found; every gate tick
checks both jumps (stop 251, entry_lost); the stop restores by compare-and-swap. The Linux gate has no twin: a mixed
session turns this off (tools/build_play_overlay.py).

## 1 Dec: a combat check without a music pick

The combat check's music step `0x70d0e0` picks the player's next track (`0x7a1300` into Player `+0x6998`) unless the
music mode (`*(*(image+0x6cf2218))`) is 4 or 5; in those two it keeps the last pick and reads it without a check
(`0x70d18a` / `0x70d194`). X4's own player has a pick from its start; a player 2..N the gate made has none until its
first pick, and a check in mode 4 or 5 before that read address 0 (player 2 crashed in a mission with an access
violation at `0x70d194`). Such a check is left out (counted as unpicked): it is music, this client's own, and the next
check in another mode picks. The music state is read through `0x6cf2218` (`0x70d146`, `0x70d173` read the pointer,
its first 32 bits are the mode); the pick at Player `+0x6998` is written at `0x70d17a` and read at `0x70d18a`.

## 5 Dec

Outside admitted frames (the load) an effect's view objects take this client's own runtime IDs
(`determinism/creation/runtime_ids.h`, `rid_load_effect_depth`).
