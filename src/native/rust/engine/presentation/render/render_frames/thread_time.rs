//! The MoveWorker clock as seen before the step's pathing kick.
use x4::data::thread_state;
use x4::{Address, tls};

use super::state::STATE;

/// Render-only frames can leave both words equal. A pause or load is never a missing short step.
pub fn previous(now: f64, prior: f64, last: f64, set: bool) -> f64 {
    if set && prior == now && last < now && now - last < 1.0 { last } else { prior }
}

/// Repair a collapsed previous time in the supplied thread block.
pub fn step_at(block: Address) {
    if STATE.fps.get() == 0 || block.is_null() {
        return;
    }
    let now = block.offset(thread_state::GAME_TIME).load_plain::<f64>();
    let at = block.offset(thread_state::PREVIOUS_TIME);
    let prior = at.load_plain::<f64>();
    let want = previous(now, prior, STATE.tls_last.get(), STATE.tls_set.get() != 0);
    STATE.tls_steps.set(STATE.tls_steps.get().wrapping_add(1));
    if want.to_bits() != prior.to_bits() {
        at.store_plain::<f64>(want);
        STATE.tls_fixed.set(STATE.tls_fixed.get().wrapping_add(1));
    }
    STATE.tls_last.set(now);
    STATE.tls_set.set(1);
}

/// Use the MoveWorker block from TLS slot zero.
pub fn step() {
    let slots = tls::slot_array();
    if !slots.is_null() {
        step_at(slots.load_plain::<Address>());
    }
}

#[cfg(test)]
mod tests {
    use super::previous;

    /// Leave pauses, resets and nonzero intervals unchanged.
    #[test]
    fn only_a_collapsed_short_step_is_restored() {
        assert_eq!(previous(2.0, 2.0, 1.9, true), 1.9);
        assert_eq!(previous(2.0, 1.8, 1.9, true), 1.8);
        assert_eq!(previous(2.0, 2.0, 1.9, false), 2.0);
        assert_eq!(previous(2.0, 2.0, 1.0, true), 2.0);
        assert_eq!(previous(2.0, 2.0, 3.0, true), 2.0);
    }
}
