//! A difference from X4 latches the session's fault; the first odd function of each kind is latched for the row
//! (C's fsc_fail and fsc_odd_note).
use core::sync::atomic::AtomicI64;
use core::sync::atomic::Ordering::{Relaxed, SeqCst};

use x4::{Address, image};

use super::state::STATE;

/// Count the difference in `counter`; the first one names the fault and its candidate (C's fsc_fail).
pub fn fault_latch(why: i32, counter: &AtomicI64, index: u32, count: u32) {
    counter.fetch_add(1, SeqCst);
    if STATE.fault.compare_exchange(0, why, SeqCst, SeqCst).is_ok() {
        STATE.fault_index.store(i64::from(index), Relaxed);
        STATE.fault_count.store(i64::from(count), Relaxed);
    }
}

/// The first function of `kind` that made a fill's class unknown: its 9.00 RVA as a LONG, 1 for none (C's
/// fsc_odd_note).
pub fn odd_latch(kind: usize, function: Address) {
    let value = if function.is_null() { 1 } else { image::rva900_of(function) as i32 };
    let _ = STATE.odd[kind].compare_exchange(0, value, SeqCst, SeqCst);
}
