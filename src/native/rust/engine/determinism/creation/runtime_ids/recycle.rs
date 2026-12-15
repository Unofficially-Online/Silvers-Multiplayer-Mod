//! Shared free-list reconciliation. The protocol owns the pool and the tables in recycle.h.
//! Both the client and the hot join decoder use these same key, partition and timing rules.
use super::c_api::lockstep_mix;

/// Steps between round boundaries.
const ROUND: u64 = 600;
/// Independently reconciled groups per round.
const GROUPS: u64 = 16;
/// Cells in each of the three partitions of a group.
const THIRD: u32 = 32;
/// At maximum load a round offers one sixteenth of the keys.
const LEVEL_MAX: u32 = 4;

/// A shared slot and its 16-bit generation form one reusable key.
pub fn key(slot: u32, generation: u32) -> u64 {
    (u64::from(generation & 0xffff) << 25) | u64::from(slot & 0x01ff_ffff)
}

/// 48-bit checksum used to recognize a single remaining key.
pub fn check(key: u64) -> u64 {
    lockstep_mix(key ^ 0x0052_4944_5343_484b) & 0xffff_ffff_ffff
}

/// The group changes every round so a crowded group can recover.
pub fn group(key: u64, round: u32) -> u32 {
    let salt = u64::from(round).wrapping_mul(0xc2b2_ae3d_27d4_eb4f);
    let value = key.wrapping_mul(0x9e37_79b9_7f4a_7c15) ^ 0x5249_4447 ^ salt;
    (lockstep_mix(value) % GROUPS) as u32
}

/// Each client measures the offer delay from its own first possible round.
pub fn mature(first: u32, wait: u32, round: u32) -> bool {
    first.wrapping_add(wait) <= round
}

/// Choose the residue offered at this load level.
pub fn share(key: u64, round: u32, level: u32) -> bool {
    let mask = (1u32 << level.min(LEVEL_MAX)) - 1;
    (lockstep_mix(key ^ 0x5249_444c_564c) as u32 & mask) == (round & mask)
}

/// Pick one cell in a third of the group.
pub fn cell(key: u64, third: u32) -> u32 {
    let mix = lockstep_mix(key ^ (0x0052_4944_4300 + u64::from(third)));
    third.wrapping_mul(THIRD).wrapping_add((mix % u64::from(THIRD)) as u32)
}

/// A positive round boundary outside the hot join hold.
pub fn due(tick: u64, hold: u64, joining: bool) -> bool {
    tick != 0 && tick.is_multiple_of(ROUND) && tick >= hold && !joining
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Both the slot and its generation distinguish pending frees.
    #[test]
    fn key_preserves_slot_and_generation() {
        assert_eq!(key(u32::MAX, u32::MAX), (1u64 << 41) - 1);
        assert_ne!(key(17, 0), key(17, 1));
    }

    /// Measure the delay from the first eligible round, including a zero delay.
    #[test]
    fn four_rounds_after_the_first_possible_offer() {
        assert!(!mature(5, 4, 8));
        assert!(mature(5, 4, 9));
        assert!(mature(5, 0, 5));
    }

    /// Freeze only on a positive boundary after the join hold expires.
    #[test]
    fn rounds_wait_for_handover() {
        assert!(!due(0, 0, false));
        assert!(!due(600, 601, false));
        assert!(!due(1200, 601, true));
        assert!(!due(1201, 601, false));
        assert!(due(1800, 1800, false));
    }
}
