//! Arming, the per-tick ownership check (stop reason 97) and the restore.
use core::ffi::c_int;
use core::ptr::null_mut;
use core::sync::atomic::Ordering;

use x4::{bridge, mem, os};

use crate::sites::{self, VIEW_PAGE_CALL, VIEW_PAGE_SHADOW, VIEW_PAGE_UNIVERSE, VIEW_SHADOW_SIZE};
use crate::state::*;
use crate::{evaluate, neighbours};

/// The fixed-tick experiment's DLL: view points refuse to share the process with it.
const FOREIGN_MODULE: &[u16] = &[
    b'x' as u16,
    b'4' as u16,
    b'l' as u16,
    b'a' as u16,
    b'n' as u16,
    b'_' as u16,
    b'f' as u16,
    b'i' as u16,
    b'x' as u16,
    b'e' as u16,
    b'd' as u16,
    b't' as u16,
    b'i' as u16,
    b'c' as u16,
    b'k' as u16,
    b'_' as u16,
    b'6' as u16,
    b'4' as u16,
    b'.' as u16,
    b'd' as u16,
    b'l' as u16,
    b'l' as u16,
    0,
];

pub fn arm(mode: c_int) -> bool {
    if view_installed.get() != 0 {
        return bridge::active() != 0 && mode == view_mode.get(); // identical rerun after a loading-UI reload
    }
    if (mode != VIEW_PLAYERS && mode != VIEW_OBSERVE)
        || bridge::active() == 0
        || bridge::boot_mode() == 0
        || bridge::boot_phase() != 0
        || bridge::tick() != 0
        || os::thread_id() != bridge::ui_thread()
    {
        return false;
    }
    if os::module_loaded(FOREIGN_MODULE) {
        view_stage.set(c"foreign_module".as_ptr());
        return false;
    }
    if !sites::pins() {
        view_stage.set(c"pins".as_ptr());
        return false;
    }
    if sites::call_state() != 0 {
        view_stage.set(c"site".as_ptr());
        return false;
    }
    if mode == VIEW_PLAYERS && view_connect_on.get() != 0 && sites::connect_state() != 0 {
        view_stage.set(c"site".as_ptr());
        return false;
    }
    for i in 0..VIEW_SITES {
        if sites::site_state(i) != 0 {
            view_stage.set(c"site".as_ptr());
            return false;
        }
    }
    if view_lock_ready.get() == 0 {
        view_lock.init();
        view_lock_ready.set(1);
    }
    if view_page.get().is_null() {
        view_page.set(sites::page_near());
    }
    if view_page.get().is_null() {
        view_stage.set(c"page".as_ptr());
        return false;
    }
    mem::own_zero(view_page.get(), 0, VIEW_PAGE_SHADOW + VIEW_SHADOW_SIZE);
    mem::own_store_u64(view_page.get(), VIEW_PAGE_CALL, sites::page_entry() as u64);
    mem::own_store_u64(view_page.get(), VIEW_PAGE_UNIVERSE, evaluate::live_universe() as u64);
    view_tick.set(u64::MAX);
    for counter in [
        &view_calls,
        &view_evaluations,
        &view_differ,
        &view_first_differ,
        &view_refreshes,
        &view_latches,
        &view_unreadable,
    ] {
        counter.set(0);
    }
    view_latched.set(0);
    view_count.set(0);
    view_previous_count.set(0);
    view_source.set(0);
    view_suits.set(0);
    view_restored.set(0);
    view_foreign.store(0, Ordering::SeqCst);
    view_depth.set(0);
    view_points.fill(null_mut());
    view_previous.fill(null_mut());
    view_previous_zone.fill(null_mut());
    view_previous_zone_id.fill(0);
    view_sector_moves.set(0);
    view_point_floors.set(0);
    view_connect_calls.store(0, Ordering::SeqCst);
    view_connect_raises.store(0, Ordering::SeqCst);
    view_refresh_owed.set(0);
    view_refresh_holds.set(0);
    view_mode.set(mode);
    view_active.swap(1, Ordering::SeqCst);
    if !sites::install_patches() {
        view_active.swap(0, Ordering::SeqCst);
        sites::remove_patches();
        view_stage.set(c"cas".as_ptr());
        return false;
    }
    view_patched.set(1);
    view_installed.set(1);
    view_stage.set(c"armed".as_ptr());
    true
}

pub fn owned() -> bool {
    if view_patched.get() == 0 {
        return true;
    }
    if sites::call_state() != 1 {
        return false;
    }
    if sites::connect_installed() != 0 && sites::connect_state() != 1 {
        return false;
    }
    for i in 0..VIEW_SITES {
        if sites::site_state(i) != 1 {
            return false;
        }
    }
    mem::own_load_u64(view_page.get(), VIEW_PAGE_CALL) == sites::page_entry() as u64
}

/// Main-thread tick check; any failure stops the gate with reason 97.
pub fn check() -> bool {
    if view_failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    let why = if os::module_loaded(FOREIGN_MODULE) {
        Some(c"foreign_module")
    } else if !owned() {
        Some(c"site_changed")
    } else if !sites::pins() {
        Some(c"block_changed")
    } else {
        None
    };
    if let Some(why) = why {
        view_stage.set(why.as_ptr());
        view_failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}

pub fn restore() {
    view_active.swap(0, Ordering::SeqCst);
    neighbours::x4vp_c_vcam_stop();
    if view_installed.get() == 0 {
        return;
    }
    if view_patched.get() != 0 {
        if !sites::remove_patches() {
            return;
        }
        view_patched.set(0);
    }
    view_restored.set(1);
    view_installed.set(0);
}
