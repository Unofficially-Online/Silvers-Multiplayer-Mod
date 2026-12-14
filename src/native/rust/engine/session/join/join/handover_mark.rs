//! The joiner's handover: permits sealed before its handover tick carry the relay's stand-in, not its own
//! proposal (they were sealed before it had one).
use x4::CText;

use super::c_api::{base_tick, based, handover, handover_set, proposal_any, replay_until_set};

/// C's join_own: the proposal a permit of step `source` holds as this client's: the stand-in before the handover.
pub fn own(source: u64, proposal: CText) -> CText {
    if based() && source < handover() { proposal_any() } else { proposal }
}

/// C's join_unsealed_ok: a permit of step `source` may lack this client's seal (before its handover).
pub fn unsealed_ok(source: u64) -> bool {
    based() && source < handover()
}

/// C's join_handover (gate.join_handover): the joiner's handover tick, once, past T; the octree's replay runs to
/// it. False: not admitted, not past T, or set before.
pub fn handover_mark(tick: u64) -> bool {
    if !based() || tick <= base_tick() || handover() != u64::MAX {
        return false;
    }
    handover_set(tick);
    replay_until_set(tick);
    true
}
