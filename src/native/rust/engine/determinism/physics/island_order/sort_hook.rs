//! The sort X4 calls through the stub, on the thread that solves the island: the new keys, X4's own sort, the ties
//! counted, the CONSTRAINT trace's capture; and the trace's actor of a body (C: iorder_sort, iorder_trace_actor).
use x4::data::jolt_contact_constraint_manager::proposed::function::QUICK_SORT_CONTACTS;
use x4::image::address;
use x4::{Address, Ordering};

use super::key_compute::{rekey_range, ties_in};
use super::state::{STATE, SortFn};

/// The counter `cell` up by `by`, as C's plain `+=`.
fn add(cell: &x4::Cell<u64>, by: u64) {
    cell.set(cell.get().wrapping_add(by));
}

/// The sort to call: the tests' own, else X4's.
fn original() -> SortFn {
    STATE
        .original
        .get()
        .unwrap_or_else(|| address(QUICK_SORT_CONTACTS.rva).as_c_fn().expect("island order: X4's sort"))
}

/// The constraints [begin, end) rekeyed, then X4's sort; the key is the only input of the solve order this
/// changes (C's iorder_sort).
pub fn sort(begin: *mut u32, end: *mut u32, manager: *mut core::ffi::c_void) {
    let sort = original();
    let (first, last, owner) =
        (Address::new(begin as usize), Address::new(end as usize), Address::new(manager as usize));
    let count = (last.value().wrapping_sub(first.value()) as isize / 4) as i64;
    let rekey = STATE.rekey.is_set() && count > 1;
    if rekey {
        add(&STATE.sorts, 1);
        add(&STATE.constraints, count as u64);
        if !rekey_range(first, last, owner) {
            STATE.failures.fetch_add(1, Ordering::SeqCst);
        }
    }
    sort(begin, end, manager);
    if rekey {
        add(&STATE.ties, ties_in(first, last, owner));
    }
}
