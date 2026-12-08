# Gravidar deadlines: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/radar/gravidar_deadlines.h`. Newest last.

## 2026-10-29: why

In a 1500-tick census run with every fix of the time and the Gravidar digest, the radar factor digest parted at tick
325, and the world state at the next capture. A unit's factor (+0x44) is written only by SetObjectFactor
`0x10b30c0`, from Object::SetParent `0x6cdab0` and from each sector's periodic factor pass.

## The factor pass in X4

U::Sector::Move (slot 674 `0x784230`, called by the component walk on the main thread) runs Positional::Move
`0x748120` at attention (+0x1ec) > 4, which moves the sector's children through their slot 674. Then, when the sector
holds a Gravidar field (+0x442) and its deadline (+0x448) is not at or after the thread's game time (TLS +0x300), it
sets the factor of every object of the sector (+0xb0) to the field's interference at its position and schedules the
next pass: at attention >= 5 now + 1 s; else now + 5 s + Random::FloatState(TLS +0x318, 1.0) `0x14ddc90`, a draw from
the shared main-thread word in the middle of the walk.

The constructor `0x781e60` sets +0x448 = 0 and nothing saves it, so the first Move after loading runs the pass: in
the ungated boot frame's walk at the load time with the boot word, which nothing keys, or at tick 1 from a walk word
that may already differ. Either way each client started with its own deadline, and the first gated low-attention
pass fell on a different tick between 300 and 360 per client. Later passes draw from the walk stream, which earlier
consumers shift (region_rng), and the 1 s or 5-6 s choice follows the sector's attention.

## The fix

The slot is swapped for `gdl_move` (main thread, boot phase 3, sectors with a field; every other Move passes through
untouched):
- the first admitted Move of each such sector (an insert-only table of runtime IDs, as the nav probe init does) sets
  +0x448 = 0 first, so every client runs the pass in that frame with the gated time, as after a fresh load;
- a Move whose pass is due at attention < 5 (no child Moves, the one draw) runs on a word keyed by (tick, sector key)
  with the caller's word restored afterwards, also on unwind. A pass moves the deadline at least 1 s ahead, so there
  is one per tick. A due pass at attention >= 5 draws nothing and runs natively, so the children's Moves keep their
  own streams; if the attention drops below 5 during that Move, its low pass draws natively and is counted
  (unscoped). A sector without a portable key keeps its natural draw (counted unmapped).

## Unit scan times

Only an AI::ActiveGravidarUnit has them (0xc8 bytes, built by `0x10b2820`; the constructor `0x10ac0c0` writes -1.0 to
all three). Its apply (slot 7 `0x10acd70`, Gravidar thread) sets +0xa8 = the thread's time, +0xb0 = time + 0.5 + a
draw from the thread word, and +0xb8 = time when it posts has_scanned (the contact set changed, or 10 s after the
last). The sector scan `0x10b34c0` applies a unit when +0xb0 is -1 or due. Nothing else in X4 writes them (slot 1
`0x10ac3d0` only marks a released unit); the gate's radar initial refresh sets the fixture units' times when they
register. With the time synced, the draw keyed and the load pass held to gated frame 1 there is no other input.
Without the hold, the load pass applies units at load time with the Gravidar thread's unkeyed word. So at
boot-phase-3 entry (after the boot drain, Gravidar idle, before the fixture registration) every active unit whose
times are not the constructor's is set back to -1 under its own lock: its first gated visit applies it, keyed, and
posts has_scanned like a new unit.

## Failures

No TLS block, an unreadable sector, a full table, an unwind, or a busy or unreadable Gravidar at admission stop the
gate (reason 121). A replaced slot is caught by the ownership check; the stop gives the slot back.

## 2026-10-30: the Linux gate

The Linux gate includes this file with its own platform facts (GDL_OWN_PLATFORM).

## 2026-12-02: both X4 builds

The addresses map to the hotfix build through the build table.

## The inputs, by switch

The key is `lockstep_seed(GDL_DOMAIN, tick, sector key, 0, 0, 0)`, the sector key its saved or created ID. The
first-Move table works as the nav probe's init table (native_gate_nav_probe_init). The other inputs of the scan
times are covered elsewhere: the time by native_gate_gravidar_time_sync, the draw by native_gate_gravidar_key_all,
the load pass held to gated frame 1 by native_gate_gravidar_load_pass; native_gate_radar_initial_refresh sets the
fixture units' times when they register (gravidar.h, frame 1's snapshot preparation).
