//! Two bounded lists. Misses are measured without requesting loads. Kept assets are touched between steps.
use x4::c::Opaque;
use x4::image;

use super::assets_load::residency;
use super::c_api::{self as c, Loader};
use super::state::{bump, sync};
use super::types::{GetAsset, INTERVAL, KEEP, MEASURE, RESIDENT};
use super::x4_needs;

/// Remember distinct misses up to the measurement limit.
pub fn missed(key: u64) {
    let count = c::noload_count.get();
    if !(0..count).any(|i| c::miss_key(i) == key) && count < MEASURE {
        c::noload_count.set(count + 1);
        c::set_miss_key(count, key);
    }
}

/// Replace the oldest key only when the list cannot grow.
pub fn add(key: u64) {
    if c::keep_on.get() == 0 {
        return;
    }
    let count = c::keep_count.get();
    if (0..count).any(|i| c::keep_key(i) == key) {
        return;
    }
    if count < KEEP {
        c::keep_count.set(count + 1);
        c::set_keep_key(count, key);
    } else {
        c::set_keep_key(c::keep_next.get(), key);
        c::keep_next.set((c::keep_next.get() + 1) % KEEP);
    }
}

/// Retain a supplied getter and initialize the default one even on a disable request.
pub fn enable(on: bool) -> bool {
    c::keep_on.set(i32::from(on));
    if c::getter().is_none() {
        c::set_getter(image::address(x4_needs::GET).as_c_fn::<GetAsset>());
    }
    if !on {
        c::keep_next.set(0);
        c::keep_count.set(0);
    }
    true
}

/// The sentinel allows the first scan at any tick.
fn due(last: u64, tick: u64) -> bool {
    last == u64::MAX || tick >= last.wrapping_add(INTERVAL)
}

/// Check each miss until the first time the engine loads it independently.
fn measure(tick: u64) {
    if c::noload.get() == 0 || c::noload_count.get() == 0 || !due(c::noload_last.get(), tick) {
        return;
    }
    c::noload_last.set(tick);
    let loader = c::native_loader();
    for i in 0..c::noload_count.get() {
        if c::seen(i) == 0 && residency(&loader, c::miss_key(i)) == Some(RESIDENT) {
            c::mark_seen(i);
            c::noload_resident.set(c::noload_resident.get().wrapping_add(1));
        }
    }
}

/// Independently acquire the manager for the keep pass, even on a tick that just measured misses.
pub fn frame(tick: u64) {
    measure(tick);
    if c::keep_on.get() != 0 && c::keep_count.get() != 0 {
        let loader = c::native_loader();
        touch(|| loader, tick);
    }
}

/// The last key replaces a dropped one and must be checked at the same index.
fn drop_key(i: u32) {
    bump(&c::keep_dropped);
    let last = c::keep_count.get() - 1;
    c::keep_count.set(last);
    c::set_keep_key(i, c::keep_key(last));
    if c::keep_next.get() > last {
        c::keep_next.set(0);
    }
}

/// Refresh resident assets at most once per interval, charging even an unavailable manager.
pub fn touch(descriptor: impl FnOnce() -> Loader, tick: u64) {
    if c::keep_on.get() == 0
        || c::installed.get() == 0
        || !sync()
        || c::phase() != 3
        || c::keep_count.get() == 0
        || !due(c::keep_last.get(), tick)
    {
        return;
    }
    c::keep_last.set(tick);
    let loader = descriptor();
    if loader.manager.is_null() || c::getter().is_none() {
        return;
    }
    let mut i = 0;
    while i < c::keep_count.get() {
        if residency(&loader, c::keep_key(i)) == Some(RESIDENT) {
            let get = c::getter().expect("asset getter");
            get(Opaque::of_value(loader.manager.value()), c::keep_key(i), 0, 1);
            bump(&c::keep_touches);
            i += 1;
        } else {
            drop_key(i);
        }
    }
}
