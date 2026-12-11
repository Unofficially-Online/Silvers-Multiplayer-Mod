//! At the stop: the timer period released (C's timer_resolution_restore).
use super::state::STATE;

/// Releases the period when one is set; it stays noted when winmm refuses.
pub fn restore() {
    if STATE.period_active.get() == 0 {
        return;
    }
    if let Some(end) = STATE.end_period.get()
        && end(STATE.period_ms.get()) == 0
    {
        STATE.period_active.set(0);
    }
}
