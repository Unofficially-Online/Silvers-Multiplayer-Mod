# Script RNG MD checks: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/md/script_rng_md.h`. Newest last.

## 2026-10-28: direct cue condition checks
MD::Cue_CheckConditions (argument: the cue; no result) draws the simulation thread's RNG word once per condition that
has a chance. The script RNG already scoped its event-handler entry (the MD::Cue slot 565 tail jump, SR_CUE). Its only
other callers are three direct calls:
- MDScheduler_Update, a due heap entry of kind 1: the timed check of a non-event cue, also during the MD start-up in
  GameClass::Load and the universe update after the load (SR_TIMED);
- Cue_EnterWaiting: an event cue entering the waiting state checks itself once (event record 0x636) (SR_WAIT);
- Cue_RaiseCueEvent: one call per listener cue of a cue event (0x633 activated, 0x637 signalled, ...) (SR_RAISE).
Each call's rel32 is redirected to a thunk by one 16-byte compare-and-swap over its aligned block (instruction
boundaries and every other byte unchanged); the return address names the call and so the source. The scope is the
SR_CUE one: owner the cue's path key, detail the cue's own event record (keyword, the saved ID of an object
argument; the raising cue's runtime ID, value type 0x12, never enters). Nesting follows the script RNG's rules.
Before this, timed checks drew from the shared natural stream and listener checks from their parent's. A return
address that is none of the three runs unscoped and is a failure (stop 86); the stop gives the calls back.

The same change held the AI update after the load (the boot hold, outside this folder).

## 2026-10-30: the Linux gate
The Linux gate defines its own pins, swap and call rewrite behind `SCRIPT_RNG_OWN_PLATFORM`.
