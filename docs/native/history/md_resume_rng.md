# MD resume RNG: history

Why the cue delays drawn during a load are keyed. The module:
`src/native/engine/determinism/scripts/md/md_resume_rng.h`. Oldest first.

## What the census showed (28 Oct 2026)

With the full fix stack, tick 0 was identical on both clients (12,376 keyed entries, 178 draws, equal keysets) and
every row key was portable. Yet from tick 1 the clients ran different FactionLogic manager cues: the listeners of
Manager_Delay (EvaluateGoals_Wait, CheckEquipmentDocks_Wait) and the delayed EvaluateGoals / CheckEquipmentDocks
actions fired at different ticks (one faction 18 against 1, another 1 against 19, one EvaluateGoals 1 against 23 with
115 draws on both). Every FactionGoal difference was downstream of that: the same goal batches ran at other ticks or
shifted the per-tick ordinals.

## The mechanism (static analysis of X4 9.00)

GameClass::Load `0x9ee7a0` -> MD start-up `0x1120600` -> `0x111fd20` -> `0x111ffa0` -> `0x110e830` -> `0x110eb80`
-> the recursive cue walk `0x1114030` (likewise `0x1120380` -> `0x1114d60`) -> `0x1115840` -> Cue_ResumeAfterLoad
`0x1115960`, which puts every loaded cue back into the MD heap. A cue saved while its `<delay>` was pending (state 2)
does not keep its due time: the call at `0x1115bad` evaluates the cue delay again (`0x111f8c0` -> `0xc59be0` ->
EvaluateRandomRange `0xc58da0`: a min/max delay draws the thread's PCG word, TLS slot 0 `+0x318`) and schedules it at
max(now + 1 ms, the saved activation time at cue `+0x1f8` + the new delay). No script entry encloses this walk, so
the draw takes the thread's natural word, which differs between processes during the load.

The session's save is about 7.08 s into a new game, so the faction managers' Manager_Delay (0..15 s) and the
EvaluateGoals / CheckEquipmentDocks instance delays were pending. Each client drew them again differently: some
became overdue at tick 1, others fell into the first seconds at different ticks.

## The fix

That one call is redirected through a thunk jump (slot 4032). Its rel32 straddles a 16-byte boundary but sits inside
one 64-byte line, so one locked 4-byte compare-and-swap writes it. The hook evaluates the delay under
`lockstep_seed(MD_RESUME_DOMAIN, tick, owner, slot, ordinal, activation)`:
- owner: FNV-1a of the static cue's path `<script>.<root>.<...>.<cue>` (`determinism/scripts/md/cue_name.h`); 0 when
  the path is refused (counted as unnamed, still portable);
- slot: the delay slot argument (cue `+0x200`), saved state;
- activation: the bits of the saved activation time (cue `+0x1f8`);
- ordinal: the count of (owner, slot, activation) in this tick; the cue walk follows the static tree and the saved
  instance order.
It restores the caller's word afterwards, also when unwinding. Pointers and runtime IDs never enter the key. The rows
keep the natural word the native draw would have used, as evidence only.

## Cue names from their own fields (1 Nov 2026)

The owner key moved from a name map to the cue's own fields, for every module.

## Default on (1 Nov 2026)

Made default off on 28 Oct; on in every session since the session defaults turned everything on. The hot join lists
it as superseded for joins (both loaders agree with each other, not with the session: `session/join/join.h`).

## The Linux gate (30 Oct 2026)

The Linux gate (`linux/gate_md_resume.h`) defines the addresses for its executable and its own patch.
