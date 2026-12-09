//! The simulation's calls by call site (ul_caller_count): (target, the image return address of the call, the one
//! above it) -> count, always on while armed, so a run whose clients part on a lazy update names the call site
//! without a row window. The MoveWorker only: no lock.
use super::state::STATE;
use super::types::{CALLERS, CHAIN, HASH_FIRST, HASH_SECOND};

/// Counts one call of `target` from `chain`'s first two sites (open addressing from the sites' hash).
pub fn count_caller(target: u32, chain: &[u32; CHAIN]) {
    let h = chain[0].wrapping_mul(HASH_FIRST) ^ chain[1].wrapping_mul(HASH_SECOND) ^ target;
    for i in 0..CALLERS as u32 {
        let e = &STATE.callers[(h.wrapping_add(i) as usize) & (CALLERS - 1)];
        if e.used.get() == 0 {
            e.used.set(1);
            e.target.set(target as u8);
            e.c0.set(chain[0]);
            e.c1.set(chain[1]);
            e.count.set(1);
            return;
        }
        if u32::from(e.target.get()) == target && e.c0.get() == chain[0] && e.c1.get() == chain[1] {
            e.count.bump();
            return;
        }
    }
    STATE.callers_full.bump();
}

/// Empties the table (the arming's memset and ul_callers_full = 0).
pub fn clear_callers() {
    for e in &STATE.callers {
        e.c0.set(0);
        e.c1.set(0);
        e.count.set(0);
        e.target.set(0);
        e.used.set(0);
    }
    STATE.callers_full.set(0);
}
