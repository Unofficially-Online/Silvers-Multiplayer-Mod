//! Arming on the UI thread after own_solver: the states, the stub page, our thread, and the call's displacement
//! swapped to the stub. A refusal names its stage (C: nsolv_memory, nsolv_arm).
use x4::data::player_controller::site::INTEGRATE_CALL_SOLVE;
use x4::data::steering_flight_control_model::proposed::pin::STEP_WHOLE;
use x4::hook::Code;
use x4::patch::CodePage;
use x4::require::pin_ok;
use x4::thread::{event_create, start};
use x4::{Address, CText, Ordering::SeqCst, OwnTable};

use super::super::own_solver::{page_fits, target_address};
use super::ahead_fly::thread_main;
use super::c_api::{self, SolveFn};
use super::rows_write::free;
use super::state::STATE;
use super::types::{SHIPS, STUB_FILL};

/// The states, allocated once: the work state, then two per ship; every place freed and `count` in use (C's
/// nsolv_memory).
pub fn memory(count: u32) -> bool {
    if STATE.work.get().is_none() {
        STATE.work.set(OwnTable::allocate());
    }
    let Some(work) = STATE.work.get() else {
        return false;
    };
    for (i, s) in STATE.ships.iter().enumerate() {
        s.states.set(Address::new(work.as_ptr().wrapping_add(1 + 2 * i) as usize));
        free(s);
    }
    STATE.count.set(count);
    true
}

/// Refused at `why`.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Arm `count` places (1..16) with own_solver armed and observing; an armed near solver answers whether it holds
/// that count (C's nsolv_arm).
pub fn arm(count: u32) -> bool {
    if STATE.installed.is_set() {
        return STATE.armed.is_set() && count == STATE.count.get();
    }
    if c_api::own_solver_armed() == 0
        || c_api::own_solver_checks() == 0
        || count == 0
        || count as usize > SHIPS
        || x4::os::thread_id() != c_api::ui_thread()
    {
        return refuse(c"state");
    }
    let site = super::site_swap::site_address();
    let now = Address::new(site).load_plain::<[u8; 5]>();
    let d = i32::from_le_bytes([now[1], now[2], now[3], now[4]]);
    if now[0] != 0xe8 || d != super::site_swap::rel(target_address()) || (site + 1) & 15 > 12 {
        return refuse(c"site");
    }
    if !pin_ok(&STEP_WHOLE) {
        return refuse(c"pins");
    }
    if !memory(count) {
        return refuse(c"memory");
    }
    if STATE.page.get().is_none() {
        STATE.page.set(CodePage::near(&INTEGRATE_CALL_SOLVE, |page| {
            page.address_at(0).is_some_and(|start| page_fits(start.value()))
        }));
    }
    let hook = Code::of::<SolveFn>(c_api::c_functions::nsolv_hook);
    let Some(page) = STATE.page.get() else {
        return refuse(c"page");
    };
    if !page.write_executable(|stub| stub.fill_int3(0, STUB_FILL) && stub.jump(0, hook)) {
        return refuse(c"page");
    }
    let th = &STATE.thread;
    th.csr.set(x4::float::mxcsr());
    STATE.stop.store(0, SeqCst);
    STATE.failed.store(0, SeqCst);
    if th.event.get().is_none() {
        th.event.set(event_create(false, false));
    }
    if th.handle.get().is_none() {
        th.handle.set(start(0, thread_main, Address::new(0), 0));
    }
    if th.event.get().is_none() || th.handle.get().is_none() {
        return refuse(c"thread");
    }
    STATE.installed.set(true);
    if !super::site_swap::swap(target_address(), super::site_swap::page_address()) {
        STATE.installed.set(false);
        return refuse(c"cas");
    }
    STATE.armed.set(true);
    STATE.stage.set(CText::of(c"armed"));
    true
}
