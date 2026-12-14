//! The per-tick check (main thread, no frame running): the pins on every tick; until the set, the clock below the
//! start value.
use core::sync::atomic::Ordering::SeqCst;

use x4::CText;

use super::clock_read::read;
use super::pins_verify::pins;
use super::state::STATE;
use super::types::CLOCK_START;

/// A clock the set may move forward: finite, not negative, below the start value (C: sclock_below).
pub fn below(value: f64) -> bool {
    value.is_finite() && (0.0..CLOCK_START).contains(&value)
}

/// 1 the session may go on; 0 it stops with the speech clock's reason (a failure is counted once) (C: sclock_tick).
pub fn tick() -> bool {
    if STATE.failures.load(SeqCst) != 0 {
        return false;
    }
    if !pins() {
        STATE.stage.set(CText::of(c"pins_changed"));
        STATE.failures.fetch_add(1, SeqCst);
        return false;
    }
    if STATE.set.is_set() {
        return true;
    }
    let before = read();
    if below(before) {
        return true;
    }
    STATE.before_bits.set(before.to_bits());
    STATE.stage.set(CText::of(c"past_value"));
    STATE.failures.fetch_add(1, SeqCst);
    false
}
