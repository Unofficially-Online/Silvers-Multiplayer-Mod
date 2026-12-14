//! Synchronous asset loads through the same manager, lock and semaphore as shape ordering.
use x4::os::{performance_counter, performance_frequency};
use x4::sync::X4Lock;
use x4::thread::{WAIT_FAILED, WAIT_SIGNALLED, WAIT_TIMED_OUT};

use super::assets_keep;
use super::c_api::{self as c, Loader};
use super::state::{bump, fail};
use super::types::{ABSENT, INVALID, RESIDENT};

/// Distinguish an invalid key from an absent asset and a fault reading its entry.
pub fn residency(loader: &Loader, key: u64) -> Option<u8> {
    if loader.manager.is_null() {
        return Some(INVALID);
    }
    let entry = c::entry(loader, key);
    if entry.is_null() {
        return Some(INVALID);
    }
    c::read_asset(entry).map(|asset| if asset.is_null() { ABSENT } else { RESIDENT })
}

/// Convert signed counter ticks by integer division and charge the full cost even on failure.
fn account(start: i64, frequency: i64) -> u32 {
    let ticks = performance_counter().wrapping_sub(start);
    let us = if frequency == 0 { 0 } else { (ticks.wrapping_mul(1_000_000) / frequency) as u64 };
    c::load_us.set(c::load_us.get().wrapping_add(us));
    if us > c::load_max_us.get() {
        c::load_max_us.set(us);
    }
    us.min(u64::from(u32::MAX)) as u32
}

/// A completed queue need not have made the asset resident.
fn check_loaded(loader: &Loader, key: u64, keep: bool) -> Option<bool> {
    match residency(loader, key) {
        None => {
            fail(c"asset_entry");
            None
        }
        Some(RESIDENT) => {
            bump(&c::loads);
            if keep {
                assets_keep::add(key);
            }
            Some(true)
        }
        Some(_) => {
            bump(&c::unloaded);
            Some(false)
        }
    }
}

/// Return the clipped row duration separately so a failed lookup can still publish it.
pub fn load(loader: &Loader, key: u64, timeout: u32, keep: bool) -> (Option<bool>, u32) {
    let Some(done) = loader.done.filter(|_| loader.queue.is_some() && !loader.lock.is_null()) else {
        fail(c"loader");
        return (None, 0);
    };
    let start = performance_counter();
    let frequency = performance_frequency();
    let waited = X4Lock::at(loader.lock)
        .plain(|| if c::queue_load(loader, key) { done.wait(timeout) } else { WAIT_FAILED });
    let us = account(start, frequency);
    if waited != WAIT_SIGNALLED {
        fail(if waited == WAIT_TIMED_OUT { c"sync_timeout" } else { c"sync_queue" });
        return (None, us);
    }
    (check_loaded(loader, key, keep), us)
}
