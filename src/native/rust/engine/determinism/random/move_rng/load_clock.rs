//! A body animation already running at load ends on the same simulation step on each client.
use x4::math::{floor, llround};
use x4::{Ordering, gate};

use super::c_api::lockstep_mix;
use super::state::STATE;

/// Clear the first ask and counters before the session starts.
pub fn reset() {
    let clock = &STATE.clock;
    clock.load_t0.set(0.0);
    clock.load_t0_set.set(0);
    clock.load_notes.store(0, Ordering::Relaxed);
    clock.load_applied.store(0, Ordering::Relaxed);
    clock.load_boot.store(0, Ordering::Relaxed);
    clock.load_digest.set(0);
    clock.load_x4_digest.set(0);
}

/// A mode change requires an armed observation clock and no issued step.
pub fn arm(mode: i32) -> bool {
    let clock = &STATE.clock;
    if (mode != 1 && mode != 2)
        || clock.installed.get() == 0
        || clock.clock_on.load(Ordering::SeqCst) == 0
        || clock.observe_on.load(Ordering::SeqCst) == 0
    {
        return false;
    }
    if clock.load_mode.load(Ordering::SeqCst) == mode {
        return true;
    }
    if gate::tick() != 0 {
        return false;
    }
    reset();
    clock.load_mode.swap(mode, Ordering::SeqCst);
    true
}

/// The first ask during simulation fixes the time even if it finds an existing play.
pub fn first(now: f64) {
    let clock = &STATE.clock;
    if gate::tick() != 0 && clock.load_t0_set.get() == 0 && clock.load_mode.load(Ordering::SeqCst) != 0 {
        clock.load_t0.set(now);
        clock.load_t0_set.set(1);
    }
}

/// Allow one second for the first sample. Round the sum of two animation floats to 1/4096 s.
fn duration(base: f64, start: f64, whole: f64) -> Option<f64> {
    if !(start <= base + 1.0) {
        return None;
    }
    let rounded = floor(whole * 4096.0 + 0.5) / 4096.0;
    (rounded > 0.0).then_some(rounded)
}

/// Fold a motion and either its shared length or its original start into the ordered digest.
fn fold(digest: u64, npc: u64, motion: u32, value: u64) -> u64 {
    let detail = lockstep_mix((u64::from(motion) << 32) ^ lockstep_mix(value));
    lockstep_mix(digest ^ lockstep_mix(npc ^ detail))
}

/// In observe mode collect the same digests and let the original note stand.
pub fn note(npc: u64, motion: u32, now: f64, start: f64, whole: f64) -> Option<(f64, f64)> {
    let clock = &STATE.clock;
    let mode = clock.load_mode.load(Ordering::SeqCst);
    if mode == 0 || gate::tick() == 0 {
        return None;
    }
    first(now);
    let base = clock.load_t0.get();
    let rounded = duration(base, start, whole)?;
    let ms = llround(start * 1000.0) as u64;
    clock.load_notes.fetch_add(1, Ordering::SeqCst);
    let digest = fold(clock.load_digest.get(), npc, motion, rounded.to_bits());
    clock.load_digest.set(digest);
    clock.load_x4_digest.set(fold(clock.load_x4_digest.get(), npc, motion, ms));
    if mode != 2 {
        return None;
    }
    clock.load_applied.fetch_add(1, Ordering::SeqCst);
    Some((base, rounded))
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Load-time animations use a common duration while later starts keep the native clock.
    #[test]
    fn two_clients_share_a_duration_only_for_load_animations() {
        let base = 100.0333;
        let a = duration(base, base - 0.1667, 0.1667 + 2.8334);
        let b = duration(base, base - 0.0333, 0.0333 + 2.9667);
        assert_eq!(a, Some(3.0));
        assert_eq!(a, b);
        assert_eq!(duration(base, base + 1.0, 1.5), Some(1.5));
        assert_eq!(duration(base, base + 1.001, 1.5), None);
        assert_eq!(duration(base, base, 0.00001), None);
        assert_eq!(duration(base, f64::NAN, 1.0), None);
    }
}
