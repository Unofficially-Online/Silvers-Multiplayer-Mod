//! Installing the stub on the UI thread before the first frame (a joiner alike): the state checked, the call X4's,
//! the pins, the page found near the site and its jump to our sort written, the counters zeroed, the call swapped
//! to the stub; arming the rekey and the CONSTRAINT trace on it (C: iorder_alloc_near, iorder_install, iorder_arm,
//! iorder_trace_arm).
use core::ffi::CStr;

use x4::image::address;
use x4::os::thread_id;
use x4::{Address, CText, Ordering};

use super::c_api;
use super::site_verify::{call_state, pins_ok, rel_to, rel_to_sort, site_rva};
use super::state::STATE;
use super::types::{CALL_BYTES, JUMP, STUB_FILL, STUB_SIZE};

/// The page reaches the site's call with rel32 (C's iorder_alloc_near's acceptance).
fn page_fits(page: *mut u8) -> bool {
    let end = address(site_rva()).value() as i64 + CALL_BYTES as i64;
    let lo = (page as usize as i64).wrapping_sub(end);
    let hi = (page as usize as i64 + STUB_SIZE as i64).wrapping_sub(end);
    lo >= i64::from(i32::MIN) && hi <= i64::from(i32::MAX)
}

/// A fresh page near the site the call reaches; NULL when none (C's iorder_alloc_near).
fn find_page() -> Address {
    Address::new(x4::patch::alloc_near(address(site_rva()).as_c(), STUB_SIZE, page_fits) as usize)
}

/// The session state allows installing: active, past the boot hold, no tick issued, on the UI thread.
fn may_install() -> bool {
    c_api::stats_active() != 0
        && !(c_api::boot_mode() != 0 && c_api::boot_phase() != 0)
        && c_api::stats_issued() == 0
        && thread_id() == c_api::ui_thread()
}

/// Refused at `why`: false.
fn refuse(why: &'static CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// The stub: int3 over its first 64 bytes, then `jmp [rip+0]` to our sort.
fn write_stub() -> bool {
    let target = c_api::sort_address().to_le_bytes();
    c_api::write_page(STATE.stub.get(), |writer| {
        writer.fill_int3(0, STUB_FILL) && writer.copy(0, &JUMP) && writer.copy(JUMP.len() as u32, &target)
    })
}

/// The counters back to zero, as C's assignment.
fn zero_counters() {
    for count in
        [&STATE.badcount, &STATE.pointerish, &STATE.ties, &STATE.unkeyed, &STATE.constraints, &STATE.sorts]
    {
        count.set(0);
    }
    STATE.failures.store(0, Ordering::SeqCst);
}

/// The stub installed, rekeying when `rekey` (false: for the CONSTRAINT trace alone) (C's iorder_install).
fn install(rekey: bool) -> bool {
    if !may_install() {
        return false;
    }
    if call_state() != 0 {
        return refuse(c"site");
    }
    if !pins_ok() {
        return refuse(c"pins");
    }
    if STATE.stub.get().is_null() {
        STATE.stub.set(find_page());
    }
    if STATE.stub.get().is_null() {
        return refuse(c"memory");
    }
    if !write_stub() {
        return refuse(c"stub");
    }
    zero_counters();
    STATE.rekey.set(rekey);
    if !c_api::swap_rel(rel_to_sort(), rel_to(STATE.stub.get())) {
        STATE.rekey.set(false);
        return refuse(c"cas");
    }
    STATE.installed.set(true);
    STATE.restored.set(false);
    STATE.stage.set(CText::of(c"armed"));
    true
}

/// gate.island_order(): the rekey armed (on the trace's stub when it is there); an identical rerun after a
/// loading-UI reload is accepted (C's iorder_arm).
pub fn arm() -> bool {
    if STATE.installed.is_set() && STATE.rekey.is_set() {
        return c_api::stats_active() != 0;
    }
    if !may_install() {
        return false;
    }
    if c_api::identities_installed() == 0 {
        return refuse(c"needs");
    }
    if STATE.installed.is_set() {
        STATE.rekey.set(true);
        STATE.stage.set(CText::of(c"armed"));
        return true;
    }
    install(true)
}

/// gate.constraint_diag(): the CONSTRAINT trace through the stub (installed here when it is off) (C's
/// iorder_trace_arm).
pub fn trace_arm() -> bool {
    if !STATE.installed.is_set() && !install(false) {
        return false;
    }
    c_api::trace_start();
    true
}
