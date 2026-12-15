//! Shared slot usage under the map lock. The test limit takes effect at the seal.
use x4::Address;

use super::state::STATE;
use super::types::{BLOCK_LAST, BLOCK_LIMIT, MODE_SET};
use super::{c_api, map_read};

/// The shared range ends just before the three reserved blocks.
pub const LIMIT: u32 = BLOCK_LIMIT * BLOCK_LAST;
/// Steps between folds of the diagnostic free-set digest.
const EPOCH: u64 = 600;

/// Request a shorter session before the seal, only in set mode.
pub fn set_limit(after: u32) -> bool {
    if STATE.mode.get() != MODE_SET || STATE.sealed.get() != 0 || !(1..=LIMIT).contains(&after) {
        return false;
    }
    STATE.limit_after.set(after);
    true
}

/// Clamp the test head to the last shared slot.
fn sealed_limit(head: u32, after: u32) -> u32 {
    head.saturating_add(after).min(LIMIT)
}

/// Apply the requested limit after loading has consumed its slots.
pub fn seal(head: u32) {
    let after = STATE.limit_after.get();
    if after != 0 {
        STATE.limit.set(sealed_limit(head, after));
    }
}

/// The sum ignores the order of removals within an epoch and objects older than the arm.
pub fn note(map: Address, slot: u32) {
    if slot < STATE.base.get() {
        return;
    }
    let key = (u64::from(map_read::slot_generation(map, slot)) << 25) | u64::from(slot);
    STATE.free_sum.set(STATE.free_sum.get().wrapping_add(c_api::lockstep_mix(key)));
    STATE.free_count.set(STATE.free_count.get().wrapping_add(1));
    STATE.free_total.set(STATE.free_total.get().wrapping_add(1));
}

/// Fold the count and sum of frees at the close of each epoch.
pub fn close(tick: u64) {
    if !tick.is_multiple_of(EPOCH) {
        return;
    }
    let count = STATE.free_count.get();
    let seed = c_api::lockstep_mix(STATE.free_digest.get() ^ tick);
    let digest = c_api::lockstep_mix(seed ^ STATE.free_sum.get() ^ (u64::from(count) << 40));
    STATE.free_digest.set(digest);
    STATE.free_epoch.set(tick / EPOCH);
    STATE.free_last.set(count);
    STATE.free_sum.set(0);
    STATE.free_count.set(0);
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Clamp a shorter session to the shared range even if addition would overflow.
    #[test]
    fn limit_counts_from_the_sealed_head_without_overflow() {
        assert_eq!(sealed_limit(0x200000, 1000), 0x200000 + 1000);
        assert_eq!(sealed_limit(LIMIT - 5, 5), LIMIT);
        assert_eq!(sealed_limit(u32::MAX, 1), LIMIT);
    }
}
