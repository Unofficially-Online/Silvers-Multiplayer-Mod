//! The gate boundary's fold: every shard's tallies summed into the totals and the frame's change.
use x4::Ordering;

use super::state::STATE;
use super::types::{field::FIELDS, path::PATHS};

/// Is the all-ship keying armed (C's actor_all_on; read by the neighbours' hooks).
pub fn armed() -> bool {
    STATE.armed.load(Ordering::SeqCst) != 0
}

/// Fold frame `tick` (main thread at the gate boundary; MoveWorker and pathing joined).
pub fn frame_count(tick: u64) {
    if !armed() {
        return;
    }
    let mut total = STATE.total.get();
    let mut delta = STATE.frame_delta.get();
    for p in 0..PATHS {
        for f in 0..FIELDS {
            let mut sum = 0u64;
            for shard in &STATE.shards {
                sum = sum.wrapping_add(shard.v[p][f].load(Ordering::SeqCst));
            }
            delta[p][f] = sum.wrapping_sub(total[p][f]);
            STATE.frame_delta.set(delta);
            total[p][f] = sum;
            STATE.total.set(total);
        }
    }
    STATE.frame_tick.set(tick);
    STATE.frames.bump();
}
