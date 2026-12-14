//! The move worker's private measurements and the UI thread's temporary HUD overrides.
use x4::{Address, Cell};

use super::types::{GRAVES, HUD, KINDS, SHIPS, Vector};
use super::x4_needs::BLOCK_BYTES;

/// One place where a predicted ship disappeared.
pub struct Grave {
    /// Tick when the move worker noticed the loss, zero if empty.
    pub tick: Cell<u64>,
    /// The last known parent.
    pub parent: Cell<Address>,
    /// Last simulated position in that frame.
    pub at: Cell<Vector>,
}

/// A kind of object seen close to one of the deaths.
pub struct Kind {
    /// Vtable RVA returned by render_radar.
    pub vt: Cell<u32>,
    /// Matching samples, zero for a free entry.
    pub count: Cell<u32>,
    /// Distance of the most recent match in metres.
    pub away: Cell<f64>,
}

/// The addresses needed to restore one temporarily replaced block.
pub struct Saved {
    /// The view-cache word we changed.
    pub slot: Cell<Address>,
    /// The original engine block.
    pub engine: Cell<Address>,
}

/// The first block has C's 64-byte alignment and the remaining blocks follow at their native stride.
#[repr(C, align(64))]
pub struct HudBlocks(pub Cell<[[u8; BLOCK_BYTES]; HUD]>);

/// The worker measurements and the UI thread's saved HUD entries.
#[repr(C, align(16))]
pub struct State {
    /// Full pose blocks copied by the UI thread before publishing their addresses.
    pub blocks: HudBlocks,
    /// Original view pointers saved in installation order.
    pub saved: [Saved; HUD],
    /// Number of entries still to restore on leaving the scope.
    pub hud_count: Cell<usize>,
    /// Successful HUD substitutions, counted by the UI thread.
    pub huds: Cell<u64>,
    /// Scratch marks for the move worker's first pass.
    pub seen: Cell<[u8; SHIPS]>,
    /// Peak simultaneous predictions.
    pub count_max: Cell<u32>,
    /// Steps measured by the move worker.
    pub steps: Cell<u64>,
    /// Predicted ships summed over those steps.
    pub drawn: Cell<u64>,
    /// New ships refused for lack of space.
    pub full: Cell<u64>,
    /// Total table update time in microseconds.
    pub us_sum: Cell<u64>,
    /// Longest update in microseconds.
    pub us_max: Cell<u64>,
    /// Greatest displacement from simulation in metres.
    pub lead_max: Cell<f64>,
    /// Greatest position correction before snapping in metres.
    pub jump_max: Cell<f64>,
    /// Recent disappearances in ring order.
    pub graves: [Grave; GRAVES],
    /// Distinct object kinds in first-seen order.
    pub kinds: [Kind; KINDS],
    /// Number of deaths, also the next ring position.
    pub died: Cell<u64>,
}

/// Initial zero state, retained across arming like the C statics.
pub static STATE: State = State {
    blocks: HudBlocks(Cell::new([[0; BLOCK_BYTES]; HUD])),
    saved: [const { Saved { slot: Cell::new(Address::NULL), engine: Cell::new(Address::NULL) } }; HUD],
    hud_count: Cell::new(0),
    huds: Cell::new(0),
    seen: Cell::new([0; SHIPS]),
    count_max: Cell::new(0),
    steps: Cell::new(0),
    drawn: Cell::new(0),
    full: Cell::new(0),
    us_sum: Cell::new(0),
    us_max: Cell::new(0),
    lead_max: Cell::new(0.0),
    jump_max: Cell::new(0.0),
    graves: [const { Grave { tick: Cell::new(0), parent: Cell::new(Address::NULL), at: Cell::new([0.0; 3]) } };
        GRAVES],
    kinds: [const { Kind { vt: Cell::new(0), count: Cell::new(0), away: Cell::new(0.0) } }; KINDS],
    died: Cell::new(0),
};
