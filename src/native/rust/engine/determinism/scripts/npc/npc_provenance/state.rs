//! What the NPC provenance keeps, on the UI thread: the rows, the cue tokens, the counters, the switch and
//! the early predicate. The thread's current frame, overflow depth and denied depth are C thread-locals
//! (c_api.rs `c_vars`). C-named fields are test-visible.
use core::ffi::c_int;

use x4::Cell;

use super::types::{CUES, CueToken, LIMIT, Sample};

/// The rows, tokens and counters (C's npc_provenance.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The rows since the last drain (C's npc_provenance_samples).
    pub samples: Cell<[Sample; LIMIT]>,
    /// The observed cues and their tokens (C's npc_provenance_cues).
    pub cues: Cell<[CueToken; CUES]>,
    /// Rows in `samples` (C's npc_provenance_count).
    pub count: Cell<u32>,
    /// Entries in `cues` (C's npc_provenance_cue_count).
    pub cue_count: Cell<u32>,
    /// Captures asked for (C's npc_provenance_calls).
    pub calls: Cell<u64>,
    /// Event values left unresolved (C's npc_provenance_unresolved).
    pub unresolved: Cell<u64>,
    /// Rows whose owner is not named (C's npc_provenance_unowned).
    pub unowned: Cell<u64>,
    /// Failures (C's npc_provenance_failures).
    pub failures: Cell<u64>,
    /// Rows, tokens or frames over the limits (C's npc_provenance_overflows).
    pub overflows: Cell<u64>,
    /// 1 while the rows are on (C's npc_provenance_enabled; npc_rng sets it).
    pub enabled: Cell<i32>,
    /// Frames before admission when this answers 1; None: boot phase 3 only (C's
    /// npc_provenance_early_eligible; only tests set it).
    pub early_eligible: Cell<Option<extern "C" fn() -> c_int>>,
}

/// The one state.
pub static STATE: State = State {
    samples: Cell::new([Sample::ZERO; LIMIT]),
    cues: Cell::new([CueToken::ZERO; CUES]),
    count: Cell::new(0),
    cue_count: Cell::new(0),
    calls: Cell::new(0),
    unresolved: Cell::new(0),
    unowned: Cell::new(0),
    failures: Cell::new(0),
    overflows: Cell::new(0),
    enabled: Cell::new(0),
    early_eligible: Cell::new(None),
};
