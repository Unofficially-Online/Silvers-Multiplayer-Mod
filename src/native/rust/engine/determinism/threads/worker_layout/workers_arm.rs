//! The arm, from the probe before the load: the pins, the counts, the Jolt entry swapped to ours; the batches
//! wait for the first pathing wake (C: wlay_arm, wlay_slot_swap).
use x4::data::job_thread_manager::global::INSTANCE as JOB_THREAD_MANAGER;
use x4::data::job_thread_manager::proposed::WORKERS;
use x4::data::path_batch::proposed::function::{CONSTRUCT_LIST, DESTROY_RANGE, VECTOR_RESERVE};
use x4::data::x_job_system::proposed::global::MAX_CONCURRENCY_ENTRY;
use x4::data::x_job_system::proposed::pin::XJOB_SYSTEM_GET_MAX_CONCURRENCY;
use x4::patch::{self, PAGE_READWRITE};
use x4::{Address, CText, Ordering, image};

use super::c_api;
use super::layout_compute::compute_layout;
use super::pins_verify::{pins_ok, read_manager};
use super::state::STATE;
use super::types::{MAX, MIN, VECTORS};

/// Jolt's concurrency entry in X4's vtable (read-only data).
pub fn jolt_entry() -> Address {
    image::address(MAX_CONCURRENCY_ENTRY.rva)
}

/// X4's GetMaxConcurrency, the entry's own value.
pub fn jolt_native() -> Address {
    XJOB_SYSTEM_GET_MAX_CONCURRENCY.entry()
}

/// The Jolt entry from `expected` to `value` (the gate's code_protect read-write, one compare-and-swap, the old
/// protection back with its answer ignored, as C's wlay_slot_swap); whether it held `expected`.
pub fn swap_jolt(expected: Address, value: Address) -> bool {
    let Some(old) = patch::protect_code(jolt_entry(), 8, PAGE_READWRITE) else {
        return false;
    };
    let actual = jolt_entry().compare_exchange_u64(expected.value() as u64, value.value() as u64);
    let _ = patch::protect_code(jolt_entry(), 8, old);
    actual == expected.value() as u64
}

/// Refused at `why`: the stage named; false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Arm for `w` workers (4..32); `pc` (test only, 0 = none): first lay out as X4 does on a PC with `pc` workers.
/// Armed already: whether it was armed with the same values.
pub fn arm(w: u32, pc: u32) -> bool {
    if STATE.armed.is_set() {
        return STATE.workers.get() == w && STATE.pc.get() == pc;
    }
    if !(MIN..=MAX).contains(&w) || (pc != 0 && !(MIN..=MAX).contains(&pc)) || image::base().is_null() {
        return refuse(c"value");
    }
    if !pins_ok() {
        return refuse(c"pins");
    }
    if !read_native_workers() {
        return refuse(c"jtm");
    }
    if read_manager().is_none() {
        return refuse(c"manager");
    }
    if jolt_entry().load_plain::<usize>() != jolt_native().value() {
        return refuse(c"slot");
    }
    if STATE.reserve.get().is_none() {
        STATE.reserve.set(Some(VECTOR_RESERVE.as_c_fn()));
    }
    if STATE.ctor.get().is_none() {
        STATE.ctor.set(Some(CONSTRUCT_LIST.as_c_fn()));
    }
    if STATE.destroy.get().is_none() {
        STATE.destroy.set(Some(DESTROY_RANGE.as_c_fn()));
    }
    STATE.workers.set(w);
    STATE.layout.set(compute_layout(w));
    STATE.jolt_value.store(w as i32, Ordering::SeqCst);
    STATE.pc.set(pc);
    STATE.pc_layout.set(if pc != 0 { compute_layout(pc) } else { [0; VECTORS] });
    if !swap_jolt(jolt_native(), c_api::jolt_code()) {
        return refuse(c"slot_swap");
    }
    STATE.jolt.set(true);
    STATE.armed.set(true);
    STATE.restored.set(false);
    STATE.applied.set(false);
    STATE.stage.set(CText::of(c"armed"));
    STATE.pending.swap(1, Ordering::SeqCst);
    true
}

/// The job thread manager's worker count into `native_workers` (guarded reads of its global and the count);
/// false when either is unreadable or the manager is NULL.
fn read_native_workers() -> bool {
    let Some(jtm) = image::read_global::<usize>(&JOB_THREAD_MANAGER).map(Address::new) else {
        return false;
    };
    if jtm.is_null() {
        return false;
    }
    match jtm.offset(WORKERS).read::<u32>() {
        Some(count) => {
            STATE.native_workers.set(count);
            true
        }
        None => false,
    }
}
