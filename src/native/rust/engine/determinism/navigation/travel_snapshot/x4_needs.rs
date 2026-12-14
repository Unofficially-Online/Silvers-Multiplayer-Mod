//! Travel snapshot's X4 fields, callback sites and their instruction layouts.
use x4::data::{navigation_agent, pathing_manager};
use x4::thunk::Slot;

/// The leader read's aligned word, at its 9.00 RVA.
pub const READ_WORD: u32 = navigation_agent::proposed::site::UPDATE_LEADER_TRAVEL_READ_WORD.rva;
/// Byte of the aligned word containing the low byte of the displacement.
pub const DISP_BYTE: usize = 7;
/// The live waypoint travel flag.
pub const FLAG: usize = navigation_agent::proposed::WAYPOINT_TRAVEL_FLAG;
/// The spare byte used for the pass.
pub const PAD: usize = navigation_agent::proposed::PADDING;
/// The two callback loads and the start of each signed displacement within its window.
pub const LOADS: [(u32, usize); 2] = [
    (pathing_manager::proposed::site::RUN_PASS_JOB_LEA_A_SITE.rva, 7),
    (pathing_manager::proposed::site::RUN_PASS_JOB_LEA_B_SITE.rva, 5),
];
/// Completion wrapper in the gate's shared thunk page (TSNAP_SLOT).
pub const JOB_OFFSET: u32 = 4064;
/// RunPass's batch job callback.
pub const JOB: Slot = Slot::at(JOB_OFFSET);
/// RunPass's two vectors, in snapshot order.
pub const VECTORS: [(usize, usize); 2] = [
    (pathing_manager::BATCHES, pathing_manager::BATCHES_END),
    (pathing_manager::BATCHES_SECOND, pathing_manager::proposed::BATCHES_SECOND_END),
];
