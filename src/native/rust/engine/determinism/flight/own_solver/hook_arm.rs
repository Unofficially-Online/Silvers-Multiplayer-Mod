//! Arming on the UI thread with the own-ship prediction armed: the states, the stub page near the call site, and
//! the call's displacement swapped to the stub. A refusal leaves everything as it was (C: osolv_memory,
//! osolv_arm).
use x4::data::player_controller;
use x4::hook::Code;
use x4::patch::CodePage;
use x4::{CText, OwnTable};

use super::c_api;
use super::call_latch::deltas;
use super::site_verify::{page_address, pins, site_address, site_state, swap, target_address};
use super::state::STATE;
use super::types::{NO_DELTA, NO_FREE, NO_HELD, NO_NOTE, RING, STUB_FILL};

/// The states and the records, allocated once (C's osolv_memory). Declared: three allocations where C makes
/// one block of RING + 2 states (pre and work after the posts); nothing reads them as one block.
pub fn memory() -> bool {
    let records = &STATE.records;
    if records.posts.get().is_none() {
        records.posts.set(OwnTable::allocate());
        records.pre.set(OwnTable::allocate());
        records.work.set(OwnTable::allocate());
    }
    if records.deltas.get().is_none() {
        records.deltas.set(OwnTable::allocate());
    }
    records.posts.get().is_some()
        && records.pre.get().is_some()
        && records.work.get().is_some()
        && records.deltas.get().is_some()
}

/// The stub page may be reached from the call site with room to spare (C's margin of 64 KiB both ways).
pub fn page_fits(page: usize) -> bool {
    let d = (page as i64).wrapping_sub(site_address() as i64 + 5);
    d > i64::from(i32::MIN) + (1 << 16) && d < i64::from(i32::MAX) - (1 << 16)
}

/// Refused at `why`.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Arm with 'present' (draws) and 'observe' (checks). An identical rerun after a loading-UI reload answers
/// whether it still holds (C's osolv_arm).
pub fn arm(draws: bool, checks: bool) -> bool {
    let switches = &STATE.switches;
    if switches.installed.is_set() {
        return switches.armed.is_set()
            && c_api::stats_active() != 0
            && draws == switches.draws.is_set()
            && checks == switches.checks.is_set();
    }
    if !draws && !checks {
        return refuse(c"mode");
    }
    let slot = c_api::stats_slot();
    if c_api::stats_active() == 0
        || x4::os::thread_id() != c_api::ui_thread()
        || c_api::opred_armed() == 0
        || slot == 0
        || slot > c_api::pilot_slots()
    {
        return refuse(c"state");
    }
    if site_state() != 0 {
        return refuse(c"site");
    }
    if (site_address() + 1) & 15 > 12 {
        return refuse(c"line");
    }
    if !pins() {
        return refuse(c"pins");
    }
    if !memory() {
        return refuse(c"memory");
    }
    if STATE.page.get().is_none() {
        STATE.page.set(CodePage::near(&player_controller::site::INTEGRATE_CALL_SOLVE, |page| {
            page.address_at(0).is_some_and(|start| page_fits(start.value()))
        }));
    }
    let hook = Code::of::<c_api::SolveFn>(c_api::c_functions::osolv_hook);
    let Some(page) = STATE.page.get() else {
        return refuse(c"page");
    };
    if !page.write(|stub| stub.fill_int3(0, STUB_FILL) && stub.jump(0, hook)) {
        return refuse(c"page");
    }
    STATE.records.notes.set([NO_NOTE; RING]);
    STATE.records.held.set([NO_HELD; RING]);
    STATE.records.free.set([NO_FREE; RING]);
    deltas().with_mut(|d| d.iter_mut().for_each(|delta| *delta = NO_DELTA));
    switches.installed.set(true);
    if !swap(target_address(), page_address()) {
        switches.installed.set(false);
        return refuse(c"cas");
    }
    switches.armed.set(true);
    switches.failed.set(false);
    switches.off.set(false);
    switches.draws.set(draws);
    switches.checks.set(checks);
    c_api::opred_path_set(i32::from(draws));
    STATE.stage.set(CText::of(c"armed"));
    true
}
