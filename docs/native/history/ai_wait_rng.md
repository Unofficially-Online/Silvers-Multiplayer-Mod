# AI wait RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/ai_wait_rng.h`.
Newest last.

## 2026-10-29: why

A census with the full fix stack (including the MD resume keys) had identical loading and tick 1, yet about 18 saved
pilots ran an idle move, a generic move or a fighter attack at their script position in ticks 1-4 on one client only,
and the same position many ticks later on the other. The selected-Wait trace of the same run showed the cause for one
of them: both clients restored its saved Wait (saved start 6.91667) during the load from different natural RNG words,
and got deadlines on either side of the load clock (7.1448 and 7.0616 against 7.083).

## The mechanism in X4 9.00 (static analysis)

`AIDirector_Import` (0x1069000) puts every saved script context back. For an ExecState saved while blocked
(`exec+0x30`) it takes the action node at the saved program slot (`exec+0x20`, from the saved blocking index through
0xb5a060), checks its blocking predicate (vtable +8) and calls its Reattach (vtable +0x28) at 0x1069bf9, returning to
0x1069bfc. `WaitAction::Reattach` (0x10a50d0) has no saved deadline: when the Wait has a duration expression
(self+0x80) it evaluates it again (self+0x78, 0xc59be0, `EvaluateRandomRange` 0xc58da0; min/max without a seed
attribute draws the thread's RNG word, TLS slot 0 +0x318) and adds the saved action start time `exec+0x28`.
(`WaitAction::Execute` 0x10a5040 adds the current game time, TLS +0x300, instead.) 0x109a490 then calls
`AIScriptContext_SetTimedWake` (0x10668b0), which installs the timed wake with reason 2 unless an earlier deadline is
pending; a Wait without a duration installs none (-1). No script entry encloses the importer, so the draw takes the
loading thread's natural word, which differs between processes.

The other Reattach methods (MoveTo, Docking, Gate, TargetPoints, WayPoints, ApproachPath, DockMasstrafficDrone,
DetachFromMassTraffic, WaitForPrevScript, ExecuteCustomTrade, Trade) reach no RNG function through direct calls
(depth 6). They re-evaluate target expressions through virtual calls and are not keyed here; the rows' "pre" measures
any draw made between two Wait restores.

## The fix

It rides on the world wait trace's entry hook on Reattach (0x10a50d0, thunk 2752..2815; installed here with the same
compare-and-swap when the trace is not configured). Every call from the importer runs under
`lockstep_seed(AI_WAIT_DOMAIN, tick, owner, stream, ordinal, start)`:
- owner: the saved ID of the context's entity (world identity map);
- stream: the script name's hash, saved script version, program slot and PC;
- start: the saved action start time's bits;
- ordinal: the count of (owner, stream, start) in this tick, in save order.

The caller's word is restored afterwards, also when unwinding. Pointers and runtime IDs never enter the key. Unmapped
owners are counted and keep the natural word, never a made-up key; the gap trace continues behind their natural draws.
Other callers pass. Rows keep the natural word as evidence, the draws, the resulting deadline (context+0x190) and
"pre", the generator steps the loading thread made since the previous Wait restore of this tick. Failures (no TLS
word, unreadable arguments, an exhausted ordinal table, an abnormal unwind) stop the session with reason 88; the stop
gives the entry back through world_wait_restore. It refuses to arm with the selected-Wait experiment
(world_wait_rng).

## 2026-10-30: the Linux gate

The Linux gate swaps the Wait's vtable slot instead of patching the entry (`AI_WAIT_OWN_PLATFORM`) and calls
`ai_wait_run` with the same key.

## 2026-12-02: both X4 builds

Addresses map to the hotfix build through the build table.

## 2026-12-04: busy saves

Long-played saves restore about 28,000 Waits in their load tick. The per-tick table of 32768 slots with 256 linear
probes ran out (table_full, stop 88 at the end of the load). It now has 262144 slots, and a new tick clears only the
slots the last one claimed (no 10 MB clear per tick). Ordinals are counts, so no key changed.
