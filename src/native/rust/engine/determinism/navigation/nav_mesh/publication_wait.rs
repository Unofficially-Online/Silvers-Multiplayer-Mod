//! Publish a generated helper or post a rebuild event with the release join's time.
use x4::Address;
use x4::c::Opaque;
use x4::data::{nav_helper, thread_state};

use super::types::REGENERATE;
use super::{c_api as c, release_wait, tiles_apply, timing};

/// Record the worker's elapsed time at the first ready point.
pub fn mark_ready() {
    if c::work_us.get() == 0 && c::build_start.get() != 0 {
        c::work_us.set(timing::since(c::build_start.get()));
    }
}

/// The TLS override can be absent or return a missing thread block.
fn set_time(time: f64) {
    let block = c::tls_block();
    if !block.is_null() {
        block.offset(thread_state::GAME_TIME).store_plain(time);
    }
}

/// A failed wait still requires the ordinary publication, held tile swaps and release marker.
#[derive(Clone, Copy)]
enum Release {
    /// Pass through to the original callback without waiting.
    Direct,
    /// A stop ended the wait before a release time was available.
    Escaped,
    /// The release join supplied the simulation time to stamp.
    Joined(f64),
}

impl Release {
    /// Use the publish argument for generation and the current build's cache for a rebuild.
    fn wait(cache: Option<Address>) -> Self {
        c::locked(|| {
            if c::active.get() == 0
                || c::background.get() == 0
                || c::snapped.get() == 0
                || c::build_released.get() != 0
                || (cache.is_none() && c::build_kind.get() != REGENERATE)
            {
                return Self::Direct;
            }
            mark_ready();
            let entered = release_wait::wait(cache.unwrap_or_else(|| c::build_cache.get()));
            let time = c::game_time.get();
            if entered { Self::Joined(time) } else { Self::Escaped }
        })
    }

    /// Publish completion under the lock only after the original callback returned.
    fn finish(self) {
        if !matches!(self, Self::Direct) {
            c::locked(|| c::build_released.set(1));
        }
    }
}

/// Site 5 stamps the helper before setting worker time and calling the native publisher.
pub fn publish(cache: Opaque, id: u64, record: Opaque) -> u64 {
    if c::lock_ready() == 0 {
        return c::publish(cache, id, record);
    }
    release_wait::slow_down();
    let release = Release::wait(Some(Address::new(cache.value())));
    if let Release::Joined(time) = release {
        if !record.is_null() {
            Address::new(record.value()).offset(nav_helper::proposed::TIME).store_plain(time);
        }
        set_time(time);
    }
    let result = c::publish(cache, id, record);
    release.finish();
    result
}

/// Site 8 swaps the tiles before dispatching the event, including during shutdown.
pub fn post(object: Opaque, event: Opaque, mut time: f64) -> u64 {
    if c::lock_ready() == 0 {
        return c::post(object, event, time);
    }
    if c::build_kind.get() == REGENERATE {
        release_wait::slow_down();
    }
    let release = Release::wait(None);
    if !matches!(release, Release::Direct) {
        tiles_apply::swap();
    }
    if let Release::Joined(at) = release {
        time = at;
        set_time(at);
    }
    let result = c::post(object, event, time);
    release.finish();
    result
}
