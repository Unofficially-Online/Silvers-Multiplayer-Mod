//! A control word and the exception flags in the same register have different lifetimes.
use super::c_api;

/// Round to nearest, exception masks set, gradual underflow.
pub const TARGET: u32 = 0x1f80;
/// The control bits counted in the histogram and copied on restore.
pub const CONTROL: u32 = 0xffc0;
/// Sticky exception flags belong to the current thread, including on restoration.
const STICKY: u32 = 0x3f;

/// Set the target controls without clearing any of the six sticky flags.
pub fn fixed(csr: u32) -> u32 {
    TARGET | (csr & STICKY)
}

/// Recover the old controls with the flags accumulated since the arm.
pub fn restored(current: u32, before: u32) -> u32 {
    (current & STICKY) | (before & CONTROL)
}

/// Count control patterns in first-seen order, ignoring a ninth distinct value.
pub fn count(csr: u32) {
    let value = csr & CONTROL;
    let mut i = 0;
    while i < c_api::KINDS.get() {
        if c_api::value(i) == value {
            c_api::count_more(i);
            return;
        }
        i += 1;
    }
    if c_api::KINDS.get() < 8 {
        c_api::set_value(c_api::KINDS.get(), value);
        c_api::count_first();
    }
}
