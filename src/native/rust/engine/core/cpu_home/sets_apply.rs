//! Applying CPU sets (C's chome_process, chome_simulation, chome_apply).
use x4::{CText, Ordering, thread};

use super::c_api;
use super::policy::core_pick;
use super::processor_read::ids;
use super::state::STATE;
use super::types::{OWN_MIN_CORES, PROCESSORS};

/// The process's default CPU sets: the processors of `mask` (every processor: none, Windows' default).
pub fn process(mask: u64) -> bool {
    let Some(set) = STATE.set.get() else {
        // C called through the pointer arming checked; never unarmed here.
        return false;
    };
    let mut list = [0u32; PROCESSORS];
    let n = ids(mask, &mut list) as usize;
    if mask == STATE.all.get() {
        c_api::set_cpu_sets(set, None)
    } else {
        n != 0 && c_api::set_cpu_sets(set, Some(&list[..n]))
    }
}

/// The simulation thread keeps every processor of base and takes core as its ideal one; core 0: as X4 left
/// it.
pub fn simulation(base: u64, core: u64) -> bool {
    let Some(set_thread) = STATE.set_thread.get() else {
        return false;
    };
    if core == 0 && STATE.thread.get() == 0 {
        return true;
    }
    let id = if core != 0 { c_api::ui_thread() } else { STATE.thread.get() };
    let access = thread::OPEN_SET_LIMITED | thread::OPEN_SET_INFORMATION | thread::OPEN_QUERY;
    let Some(handle) = (if id != 0 { thread::open(id, access) } else { None }) else {
        if core == 0 {
            STATE.thread.set(0);
        }
        return core == 0;
    };
    let mut list = [0u32; PROCESSORS];
    let n = if core != 0 { ids(base, &mut list) as usize } else { 0 };
    let ok = c_api::set_thread_cpu_sets(set_thread, handle, (core != 0).then_some(&list[..n]));
    if ok && core != 0 {
        let was = handle.set_ideal_processor(core.trailing_zeros());
        if was != u32::MAX && STATE.thread.get() != id {
            STATE.thread.set(id);
            STATE.ideal.set(was);
        }
    }
    if core == 0 {
        if STATE.ideal.get() < PROCESSORS as u32 {
            handle.set_ideal_processor(STATE.ideal.get());
        }
        STATE.thread.set(0);
    }
    handle.close();
    ok
}

/// The processors for `role` (the place-th X4 on its half) and, when on, the simulation thread's core.
pub fn apply(role: i32, place: u32) {
    let home = STATE.home.get().mask;
    let all = STATE.all.get();
    let base = if home == 0 || role < 0 {
        all
    } else if role != 0 {
        all & !home
    } else {
        home
    };
    let own = STATE.own.get();
    let on = STATE.fast_cores.get() >= OWN_MIN_CORES
        && STATE.set_thread.get().is_some()
        && (own == 1 || (own == 2 && (c_api::issued() >> 8) & 1 == 0));
    let core = if on {
        let count = STATE.core_count.get() as usize;
        core_pick(&STATE.cores.get()[..count], base, place)
    } else {
        0
    };
    if role == STATE.role_now.get()
        && base == STATE.base_now.get()
        && core == STATE.core_now.get()
        && (core == 0 || STATE.thread.get() == c_api::ui_thread())
    {
        return;
    }
    if !process(base & !core) || !simulation(base, core) {
        STATE.stage.set(CText::of(c"set"));
        return;
    }
    if role != STATE.role_now.get() || base != STATE.base_now.get() {
        STATE.moves.fetch_add(1, Ordering::SeqCst);
    }
    if core != STATE.core_now.get() {
        STATE.core_moves.fetch_add(1, Ordering::SeqCst);
    }
    STATE.role_now.set(role);
    STATE.base_now.set(base);
    STATE.core_now.set(core);
    STATE.stage.set(CText::of(c"armed"));
}
