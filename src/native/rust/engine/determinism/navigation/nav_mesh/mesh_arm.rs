//! Verify the original mesh sites, prepare the worker and hand all live calls to their hooks.
use core::ffi::CStr;

use x4::data::nav_mesh_cache;
use x4::sync::X4Lock;
use x4::thread::Handle;
use x4::{Address, image, os, thread};

use super::types::{ASYNC, OBSERVE, OFF, SITES, SYNC};
use super::{
    c_api as c, cache_read, join_wait, model_read, session_reset, sites_install, sites_verify, watch_install,
    worker_gate,
};

/// Armed UI reloads can supply the same nine fields, including an implicit zero pair cost.
pub fn set_model(bytes: &[u8]) -> bool {
    let Some(model) = model_read::parse(bytes) else {
        return false;
    };
    if c::installed.get() != 0 {
        return c::model.get() == model;
    }
    c::model.set(model);
    true
}

/// Apply the release choice only before arming.
pub fn set_release(agreed: bool) -> bool {
    if c::installed.get() != 0 {
        return c::agreed.get() == i32::from(agreed);
    }
    c::agreed.set(i32::from(agreed));
    true
}

/// Reloaded pose selection must agree with the current mode.
pub fn set_pose(sim: bool) -> bool {
    if c::installed.get() != 0 {
        return c::pose_sim.get() == i32::from(sim);
    }
    c::pose_sim.set(i32::from(sim));
    true
}

/// Require a live cache, readable counts and a semaphore before sampling the run flag.
fn semaphore() -> Option<Handle> {
    let cell = image::address(nav_mesh_cache::global::INSTANCE.rva);
    let cache = cell.read::<Address>().filter(|at| !at.is_null())?;
    cache_read::pending(cache).filter(|&n| n >= 0)?;
    let semaphore = c::read_handle(cache.offset(nav_mesh_cache::SEMAPHORE))?;
    (!worker_gate::stopping(cache)).then_some(semaphore)
}

/// Create both gather events before checking either allocation.
fn events() -> bool {
    if c::open_event().is_none() {
        c::save_open(thread::event_create(true, true));
    }
    if c::open_event().is_none() {
        return false;
    }
    if c::wake().is_none() {
        c::save_wake(thread::event_create(false, false));
    }
    if c::done().is_none() {
        c::save_done(thread::event_create(false, false));
    }
    c::wake().is_some() && c::done().is_some()
}

/// Reuse the same page on subsequent attempts, including after a partial reversal.
fn prepare() -> Result<Handle, &'static CStr> {
    if (0..SITES).any(|i| sites_verify::state(i) != 0) {
        return Err(c"site");
    }
    if !sites_verify::pins_ok() {
        return Err(c"pins");
    }
    let semaphore = semaphore().ok_or(c"cache")?;
    if c::stubs.get().is_null() {
        c::stubs.set(c::allocate_page(sites_verify::address(0)));
    }
    if c::stubs.get().is_null() {
        return Err(c"memory");
    }
    if !sites_install::write_stubs() {
        return Err(c"stubs");
    }
    if !events() {
        return Err(c"event");
    }
    Ok(semaphore)
}

/// Reinitialize under the test-visible lock before changing the live callbacks.
fn start(mode: i32) {
    if mode == OBSERVE {
        c::pose_sim.set(0);
    }
    if c::lock_ready() == 0 {
        X4Lock::at(c::lock_address()).initialize();
        c::mark_lock_ready();
    }
    c::locked(|| {
        session_reset::reset();
        session_reset::begin(mode);
    });
    c::bind_native();
}

/// Arm only from the UI worker before the first frame. Already installed modes support reload.
pub fn arm(mode: i32) -> bool {
    if c::installed.get() != 0 {
        return c::session_active() != 0 && c::mode.get() == mode;
    }
    if c::session_active() == 0
        || c::boot_mode() == 0
        || c::boot_phase() != 0
        || c::issued() != 0
        || os::thread_id() != c::ui_thread()
        || !matches!(mode, OBSERVE | SYNC | ASYNC)
    {
        return false;
    }
    let semaphore = match prepare() {
        Ok(handle) => handle,
        Err(stage) => {
            c::set_stage(stage.as_ptr());
            return false;
        }
    };
    start(mode);
    if !sites_install::claim() {
        c::mode.set(OFF);
        c::set_stage(c"cas".as_ptr());
        return false;
    }
    c::installed.set(1);
    c::set_stage(c"armed".as_ptr());
    if matches!(mode, SYNC | ASYNC) {
        semaphore.release(1);
    }
    true
}

/// A previous failure opens the gate without changing the recorded reason.
pub fn check() -> bool {
    if c::failure_count() != 0 {
        join_wait::open_builds();
        return false;
    }
    let why = if !sites_install::owned() {
        c"site_changed"
    } else if !sites_verify::pins_ok() {
        c"block_changed"
    } else {
        return true;
    };
    join_wait::open_builds();
    c::fail(why);
    false
}

/// Open the worker before restoring diagnostics and finally the build sites.
pub fn restore() {
    if c::installed.get() == 0 {
        return;
    }
    join_wait::open_builds();
    watch_install::uninstall();
    if sites_install::unpatch() && c::watch_on.get() == 0 {
        c::installed.set(0);
        c::restored.set(1);
    }
}
