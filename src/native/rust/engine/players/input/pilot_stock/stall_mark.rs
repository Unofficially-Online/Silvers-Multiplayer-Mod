//! The stall mark (C: pilot_stock/stall.h): a capture PSTK_HITCH_MS or more after this client's last one, with no
//! save of its own between, marks its record (PSTK_FLAG_HITCH): the relay's stall report, which cancels SETA.
//! A save holds every client's step on purpose (session/join), so it notes its own time and is no stall.
use core::sync::atomic::Ordering;

use super::c_api::seta_armed;
use super::state::STATE;
use super::types::{FLAG_HITCH, HITCH_MS};

/// The stall mark of a capture at wall time `now` (milliseconds, SETA armed); the capture's time noted (C:
/// pstk_hitch_mark).
pub fn hitch_mark(now: u64) -> u8 {
    let last = STATE.capture_ms.get();
    let hitch = seta_armed() && last != 0 && now.wrapping_sub(last) >= HITCH_MS && STATE.hold_ms.get() < last;
    STATE.capture_ms.set(now);
    if hitch {
        STATE.hitches.fetch_add(1, Ordering::SeqCst);
        FLAG_HITCH
    } else {
        0
    }
}
