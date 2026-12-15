//! The decision our page asks for each pass-1 visit of a body this PC did not queue for drawing: skip its
//! attachment copy and bounds (true) or let X4 do them (false). A body is refreshed on its first visit and every
//! K-th after; a body whose table entry holds another is refreshed (fail-safe).
use core::sync::atomic::Ordering::Relaxed;

use super::state::{BODIES, COUNT, ON, STATE};

/// The entry of `instance` in the visit table and its tag.
fn entry_of(instance: usize) -> (usize, u64) {
    let key = (instance >> 4) as u64;
    let hash = key.wrapping_mul(0x9e37_79b9_7f4a_7c15) >> 40;
    ((hash as usize) & (BODIES - 1), key & 0xffff_ffff_ffff)
}

/// A different tag always refreshes. Keep the phase modulo K so even K = 3 stays regular across 65536 visits.
const fn advance(now: u64, tag: u64, k: u64) -> (u64, bool) {
    let age = if now >> 16 != tag { 0 } else { ((now & 0xffff) + 1) % k };
    (tag << 16 | age, age != 0)
}

/// Compile-time comparison against a per-body visit counter for fixed and pseudorandom K and tag collisions.
const _: () = {
    let mut seed = 12345u32;
    let mut run = 0;
    while run < 32 {
        seed = seed.wrapping_mul(1664525).wrapping_add(1013904223);
        let k = match run {
            0 => 1,
            1 => 4,
            2 => 255,
            _ => (seed as u64 % 255) + 1,
        };
        let mut i = 0;
        let mut slot = 0;
        let mut visits = 0u64;
        while i < 600 {
            let tag = if i < 333 { 1 } else { 2 };
            if i == 333 {
                visits = 0;
            }
            let (next, skip) = advance(slot, tag, k);
            assert!(skip != visits.is_multiple_of(k));
            visits += 1;
            slot = next;
            i += 1;
        }
        run += 1;
    }
};

/// Whether this visit of `instance` would skip under K: its visit count advanced.
fn due_skip(instance: usize) -> bool {
    let k = u64::from(STATE.k.load(Relaxed).max(1));
    let (at, tag) = entry_of(instance);
    let slot = &STATE.bodies[at];
    let now = slot.load(Relaxed);
    if now != 0 && now >> 16 != tag {
        STATE.collisions.fetch_add(1, Relaxed);
    }
    let (next, skip) = advance(now, tag, k);
    slot.store(next, Relaxed);
    skip
}

/// Our page's call (rcx = the ActorInstance): nonzero = jump past X4's attachment copy and bounds.
pub extern "C" fn decide(instance: usize) -> u32 {
    let mode = STATE.mode.load(Relaxed);
    if instance == 0 || (mode != COUNT && mode != ON) {
        return 0;
    }
    STATE.visits.fetch_add(1, Relaxed);
    if !due_skip(instance) {
        return 0;
    }
    STATE.skips.fetch_add(1, Relaxed);
    u32::from(mode == ON)
}
