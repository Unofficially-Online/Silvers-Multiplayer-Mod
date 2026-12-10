//! The sort X4 calls through the stub, on the thread that solves the island: the new keys, X4's own sort, the ties
//! counted, the CONSTRAINT trace's capture; and the trace's actor of a body (C: iorder_sort, iorder_trace_actor).
use x4::data::component::RUNTIME_ID;
use x4::data::jolt_body::proposed::USER_DATA;
use x4::data::jolt_contact_constraint_manager::proposed::function::QUICK_SORT_CONTACTS;
use x4::data::physics_body_record::proposed::OWNER;
use x4::image::address;
use x4::{Address, Ordering};

use super::c_api;
use super::key_compute::{array_of, rekey_range, ties_in};
use super::state::{STATE, SortFn};
use super::types::WATCH_ACTOR_BASE;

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
    if c_api::trace_on() != 0 && count > 0 {
        match (!owner.is_null()).then(|| array_of(owner)).flatten() {
            Some(array) => c_api::trace_capture(begin, end, array.as_c(), c_api::stats_issued()),
            None => c_api::trace_failed(),
        }
    }
}

/// The CONSTRAINT trace's fixture actor (1..) of a body, or 100 + its index for a ship of the motion watch, else
/// 0 (C's iorder_trace_actor: contact.h's contact_actor without the registry).
pub fn trace_actor(body: Address) -> u32 {
    let found = (!body.is_null())
        .then(|| body.offset(USER_DATA).read::<usize>())
        .flatten()
        .filter(|record| *record != 0)
        .and_then(|record| Address::new(record).offset(OWNER.offset).read::<usize>())
        .filter(|component| *component != 0)
        .and_then(|component| {
            Address::new(component).offset(RUNTIME_ID.offset).read::<u64>().map(|id| (component, id))
        });
    let Some((component, id)) = found else {
        return 0;
    };
    for i in 0..c_api::actor_capacity() {
        if component == c_api::actor_component(i) && id == c_api::actor_id(i) {
            return i + 1;
        }
    }
    let count = c_api::motion_watch_count();
    if count != 0 {
        let key = c_api::identity_key(id);
        let mut k = 0;
        while key != 0 && k < count && k < c_api::motion_watch_max() {
            if c_api::motion_watch_saved(k) == key {
                return WATCH_ACTOR_BASE + k;
            }
            k += 1;
        }
    }
    0
}
