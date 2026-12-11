//! Whether the block is still ours, and the tick check (C: pbud_owned, pbud_check).
use x4::{CText, Ordering};

use super::c_api;
use super::state::STATE;
use super::types::{SIZE, block_at};

/// Not installed, or the block holds exactly our bytes.
pub fn owned() -> bool {
    !c_api::installed() || block_at().load_plain::<[u8; SIZE]>() == STATE.ours.get()
}

/// Gate tick: false on any earlier failure or a changed block (the gate stops with STOP_REASON).
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if !owned() {
        STATE.stage.set(CText::of(c"site_changed"));
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}
