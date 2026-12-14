//! The spline model's vtable entry: swapped to our hook at boot after the pins (the join's and the refresh's
//! only when they are on), back at the stop; the join for all armed on the UI thread before the first
//! admitted frame (C's spline_swap, spline_install, spline_restore, spline_join_all_arm).
use core::ffi::{CStr, c_int};

use x4::data::{avoidance_cache, spline_calculator, spline_flight_control_model};
use x4::{Address, gate, image, os, patch, pin_ok};

use super::c_api;
use super::state::STATE;

/// A foreign fixed-tick DLL that owns X4's timing: with it loaded the hook stays out.
const FOREIGN_MODULE: &CStr = c"x4lan_fixedtick_64.dll";

/// The model's update entry in its vtable (C's X4P(SPLINE_ENTRY)).
fn entry() -> Address {
    image::address(spline_flight_control_model::site::VTABLE_UPDATE.rva)
}

/// X4's update as the entry holds it (C's X4P(SPLINE_UPDATE)).
fn x4_update() -> Address {
    image::address(spline_flight_control_model::function::UPDATE.rva)
}

/// The entry from `expected` to `value` by one pointer compare-and-swap under a read-write protection change;
/// whether it held `expected` (C's spline_swap).
pub fn swap(expected: Address, value: Address) -> bool {
    patch::swap_entry(entry(), expected, value)
}

/// The fresh obstacle geometry's pins: the Agent's full update and the avoidance cache refresh, whole.
fn refresh_pins() -> bool {
    c_api::agent_full() != 0 && pin_ok(&avoidance_cache::proposed::pin::REFRESH_WHOLE)
}

/// The join's pins: the Agent's full update, path option 1, the calculator's loop head, its job, its queue
/// and the route request builder.
fn join_pins() -> bool {
    c_api::agent_full() != 0
        && c_api::path_options() & 1 != 0
        && pin_ok(&spline_calculator::proposed::pin::THREAD_LOOP_HEAD)
        && pin_ok(&spline_calculator::function::RUN)
        && pin_ok(&spline_calculator::proposed::pin::ENQUEUE_WHOLE)
        && pin_ok(&spline_flight_control_model::proposed::pin::REQUEST_ROUTE_WHOLE)
}

/// Install at boot after the Agent update: a snapshot boot, no fixed-tick DLL, the pins (the refresh's and
/// the join's when on), then the swap; `refresh` and `join` are the boot options. False: stop 57.
pub fn install(refresh: c_int, join: c_int) -> bool {
    if gate::boot_mode() == 0
        || c_api::agent_installed() == 0
        || os::module_loaded_c(FOREIGN_MODULE)
        || !pin_ok(&spline_flight_control_model::proposed::pin::UPDATE_WHOLE)
        || (refresh != 0 && !refresh_pins())
        || (join != 0 && !join_pins())
        || !swap(x4_update(), c_api::hook_address())
    {
        return false;
    }
    STATE.refresh.set_raw(refresh);
    STATE.join.set_raw(join);
    STATE.installed.set(true);
    true
}

/// At the stop: X4's update back in the entry when ours is installed; `restored` is whether the swap found
/// ours, and only then is the hook no longer installed (C's spline_restore).
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    let restored = swap(c_api::hook_address(), x4_update());
    STATE.restored.set(restored);
    if restored {
        STATE.installed.set(false);
    }
}

/// gate.spline_join_all: every admitted frame's update waits for its route from now on; only with the hook
/// and the join installed, before a session's first step, on the UI thread; true when armed (now or before).
pub fn join_all_arm() -> bool {
    if STATE.join_all.is_set() {
        return true;
    }
    if !STATE.installed.is_set()
        || !STATE.join.is_set()
        || !gate::active()
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        return false;
    }
    STATE.join_all.set(true);
    true
}
