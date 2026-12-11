//! The block from one state to the other with every other thread held by the thread freezer (kept C) and none
//! inside the block (C: pbud_block_clear, pbud_switch).
use x4::patch::write_code_checked;
use x4::thread::{CONTROL, Handle, sleep};

use super::c_api;
use super::state::STATE;
use super::types::{SIZE, SWITCH_ATTEMPTS, block_at};

/// Frozen thread `thread` stands outside the block; false when its registers are unreadable.
fn thread_clear(thread: Option<Handle>, low: u64, high: u64) -> bool {
    let Some(context) = thread.and_then(|t| t.context(CONTROL)) else {
        return false;
    };
    let rip = context.rip();
    !(rip >= low && rip < high)
}

/// No frozen thread stands inside the block (each frozen thread asked in turn, the first answer "no" ends it).
fn block_clear() -> bool {
    let low = block_at().value() as u64;
    let high = low + SIZE as u64;
    (0..c_api::frozen_count()).all(|t| thread_clear(c_api::frozen_thread(t), low, high))
}

/// The block from `from` to `to`, tried up to SWITCH_ATTEMPTS times while a thread stands in it; whether it
/// held `from`, was written and its protection and the instruction cache came back.
pub fn switch(from: &[u8; SIZE], to: &[u8; SIZE]) -> bool {
    for _ in 0..SWITCH_ATTEMPTS {
        if !c_api::freeze() {
            return false;
        }
        if !block_clear() {
            c_api::thaw();
            STATE.busy.bump();
            sleep(1);
            continue;
        }
        let at = block_at();
        let ok = at.load_plain::<[u8; SIZE]>() == *from && write_code_checked(at, to);
        c_api::thaw();
        return ok;
    }
    false
}
