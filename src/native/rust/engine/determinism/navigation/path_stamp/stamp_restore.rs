//! The stop (C: pstamp_restore): the mode off and the step's state cleared; the lists event stays, as the pathing
//! thread may still set it.
use x4::Ordering;

use super::state::STATE;

/// Turn path stamp off at the stop.
pub fn restore() {
    STATE.switches.mode.swap(0, Ordering::SeqCst);
    STATE.step.listed.set(false);
    STATE.step.open.set(false);
    STATE.step.recorded.set(false);
}
