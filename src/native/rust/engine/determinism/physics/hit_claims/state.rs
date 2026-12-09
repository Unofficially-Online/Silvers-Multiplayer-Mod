//! What the hit claims keep between calls. The frame thread writes all of it (admission and resolution run on
//! the tick); the status row reads the counters from the UI thread without a lock.
use x4::{CText, Cell};

use super::types::{CONSUMED_CAP, RESULTS, RING, STAGED_MAX, Staged};

/// The status row's names for the verdicts, by verdict number (never written).
pub static RESULT_NAMES: Cell<[CText; RESULTS]> = Cell::new([
    CText::of(c"applied"),
    CText::of(c"late"),
    CText::of(c"far"),
    CText::of(c"projectile"),
    CText::of(c"consumed"),
    CText::of(c"target"),
    CText::of(c"owner"),
    CText::of(c"self"),
    CText::of(c"point"),
    CText::of(c"distance"),
    CText::of(c"pvp_policy"),
    CText::of(c"apply"),
    CText::of(c"deferred"),
]);

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Keys of projectiles already consumed; the first `consumed_count` count.
    pub consumed: Cell<[u64; CONSUMED_CAP]>,
    /// How many keys of `consumed` count.
    pub consumed_count: Cell<u32>,
    /// Claims staged per apply tick: `RING` rows of `STAGED_MAX` places (C's `[RING][STAGED_MAX]`).
    pub stage_ring: Cell<[[Staged; STAGED_MAX]; RING]>,
    /// The tick each ring row holds claims for.
    pub stage_tick: Cell<[u64; RING]>,
    /// How many places of each ring row are used.
    pub stage_count: Cell<[u32; RING]>,
    /// How many claims ended in each verdict.
    pub counts: Cell<[u64; RESULTS]>,
    /// The sum of every claim's receipt mix since arming.
    pub receipt_total: Cell<u64>,
    /// Claims dropped because their tick's row was full.
    pub stage_overflow: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    consumed: Cell::new([0; CONSUMED_CAP]),
    consumed_count: Cell::new(0),
    stage_ring: Cell::new(
        [[Staged {
            claim: super::types::Claim {
                kind: 0,
                flags: 0,
                observe16: 0,
                pad_after_observe: [0; 6],
                projectile: 0,
                target: 0,
                point: [0; 3],
                pad_after_point: [0; 2],
            },
            observe: 0,
            apply: 0,
            slot: 0,
            index: 0,
        }; STAGED_MAX]; RING],
    ),
    stage_tick: Cell::new([0; RING]),
    stage_count: Cell::new([0; RING]),
    counts: Cell::new([0; RESULTS]),
    receipt_total: Cell::new(0),
    stage_overflow: Cell::new(0),
};
