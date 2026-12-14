//! Park the cache worker between joins. Except at semaphore entry, callers hold the mesh lock.
use x4::data::nav_mesh_cache;
use x4::thread::{Handle, WAIT_FAILED, WAIT_SIGNALLED, WAIT_TIMED_OUT};
use x4::{Address, image};

use super::c_api as c;
use super::types::{ARRIVED, ASYNC, FORCED, GATE_WAIT, PARKED, POLL_MS, RUN, SYNC, TAKE_WAIT};

/// The worker acts freely in observe mode.
pub fn gated() -> bool {
    matches!(c::mode.get(), SYNC | ASYNC)
}

/// The cache's shutdown waits for its worker, so the worker cannot wait for another join.
pub fn stopping(cache: Address) -> bool {
    cache.is_null() || cache.offset(nav_mesh_cache::RUNNING).load_plain::<u8>() == 0
}

/// Release the worker for good before making the failure visible to the gate.
pub fn stop(why: &'static core::ffi::CStr) {
    c::closed.set(0);
    c::joining.set(0);
    if let Some(event) = c::open_event() {
        event.set();
    }
    c::fail(why);
}

/// Count a cache shutdown separately from a world reset.
pub fn shutdown() {
    c::released.set(c::released.get().wrapping_add(1));
    stop(c"shutdown");
}

/// The first arrival or forced close claims the gate. A failed worker must remain free.
pub fn close(how: i32) {
    if c::gate.get() != GATE_WAIT {
        return;
    }
    c::gate.set(how);
    if c::failure_count() == 0 && c::joining.get() == 0 {
        c::closed.set(1);
        if let Some(event) = c::open_event() {
            event.reset();
        }
    }
}

/// Native work is allowed before the first load, while the boot menu is still active.
pub fn before_load() -> bool {
    if !gated() || c::gate.get() != GATE_WAIT {
        return false;
    }
    if c::boot_mode() != 0 && c::boot_phase() == 0 && c::issued() == 0 {
        return true;
    }
    close(FORCED);
    false
}

/// Poll the manual-reset event without holding the mesh lock.
pub fn poll() {
    if let Some(event) = c::open_event() {
        event.wait(POLL_MS);
    }
}

/// Count a take or build only on its first actual wait across any number of joins.
pub fn wait_closed(cache: Address, mut count_once: impl FnMut()) {
    while gated() && c::closed.get() != 0 {
        if stopping(cache) {
            shutdown();
            break;
        }
        count_once();
        c::leave();
        poll();
        c::enter();
    }
}

/// A successful semaphore wait can still have to wait for an open join.
fn take(cache: Address) {
    c::thread_state.set(TAKE_WAIT);
    if !before_load() {
        let mut counted = false;
        wait_closed(cache, || {
            if !counted {
                c::gated.set(c::gated.get().wrapping_add(1));
                counted = true;
            }
        });
    }
    c::thread_state.set(RUN);
}

/// Async workers first try a nonblocking take and tell the join when they park.
pub fn wait(cache: Address, semaphore: Option<Handle>, ms: u32) -> u32 {
    let park = c::lock_ready() != 0
        && c::locked(|| {
            if gated() {
                close(ARRIVED);
            }
            c::mode.get() == ASYNC
        });
    let wait = |timeout| semaphore.map_or(WAIT_FAILED, |handle| handle.wait(timeout));
    let mut result = wait(if park { 0 } else { ms });
    if park && result == WAIT_TIMED_OUT {
        c::locked(|| c::thread_state.set(PARKED));
        result = wait(ms);
    }
    if c::lock_ready() != 0 {
        c::locked(|| {
            if result == WAIT_SIGNALLED {
                take(cache);
            } else if !park {
                c::thread_state.set(RUN);
            }
        });
    }
    result
}

/// The cache's semaphore wait reads the current cache pointer before inspecting the lock.
pub fn wait_current(semaphore: Option<Handle>, ms: u32) -> u32 {
    let cell = image::address(nav_mesh_cache::global::INSTANCE.rva);
    wait(Address::new(cell.load_plain()), semaphore, ms)
}
