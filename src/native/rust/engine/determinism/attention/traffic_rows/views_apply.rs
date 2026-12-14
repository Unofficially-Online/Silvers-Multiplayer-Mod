//! Run the traffic update once per view in the zone's sector.
use x4::data::mass_traffic_object::proposed::LAST_UPDATE_TIME;
use x4::{Address, os};

use super::c_api as c;
use super::networks_read::{LIMIT, Objects};
use super::queues_log::{self, Source};
use super::types::{OBSERVE, OFF, VIEW, VIEWS};
use super::{watch_log, x4_needs};

/// True only in the current thread's own traffic pass.
pub fn ours() -> bool {
    let thread = c::pass_thread.get();
    thread != 0 && thread == os::thread_id()
}

/// Suppress this pass's writes in observe mode, the renderer's writes in view mode.
pub fn skip(ours: bool) -> bool {
    c::mode.get() == if ours { OBSERVE } else { VIEW }
}

/// Clear the thread seen by the hook before releasing the pass.
fn leave() {
    c::hook_thread.set(0);
    c::pass_thread.set(0);
}

/// First arm clears pass counters independently of the join and queue tables.
pub fn reset() {
    c::mode.set(OFF);
    leave();
    c::grown.set(0);
    c::relative.set(0);
    c::draw_skipped.set(0);
    c::filter_skipped.set(0);
    c::place_skipped.set(0);
    c::calls.set(0);
    c::zones.set(0);
    for k in 0..2 {
        c::clear_pair(k);
    }
}

/// Preserve last-update words in observe mode across the reentrant call to X4.
fn update(network: Address, zone: Address, view: Address) {
    let mut times = [0u64; LIMIT];
    let saved = (c::mode.get() == OBSERVE).then(|| Objects::read(network));
    if let Some(objects) = &saved {
        for (&object, time) in objects.entries().iter().zip(&mut times) {
            c::read_into(object.offset(LAST_UPDATE_TIME), time);
        }
    }
    c::pass_thread.set(os::thread_id());
    if c::mode.get() == OBSERVE {
        c::hook_thread.set(c::pass_thread.get());
    }
    x4_needs::update(network, zone, view);
    leave();
    c::count_calls();
    if let Some(objects) = saved {
        for (&object, &time) in objects.entries().iter().zip(&times) {
            object.offset(LAST_UPDATE_TIME).store_plain(time);
        }
    }
}

/// Enter only when a view belongs to this sector and no other pass is in flight.
pub fn run(network: Address, zone: Address) {
    if c::mode.get() == OFF || network.is_null() || zone.is_null() || c::pass_thread.get() != 0 {
        return;
    }
    let sector = x4_needs::sector(zone);
    let count = c::shape_count();
    let watched = watch_log::watching(network);
    if sector.is_null() || count <= 0 {
        if watched {
            c::count_nopoint();
        }
        return;
    }
    let camera = x4_needs::camera();
    let mut any = false;
    for i in 0..(count as u32).min(VIEWS as u32) {
        let point = c::point(i);
        if point.is_null() || c::point_sector(i) != sector {
            continue;
        }
        if watched {
            c::count_passes();
            watch_log::note(watch_log::PASS, 0);
        }
        if !any {
            c::count_zones();
            any = true;
        }
        update(network, zone, x4_needs::prepare_view(i, point, camera));
    }
    if watched && !any {
        c::count_nopoint();
    }
    if any {
        queues_log::note(network, Source::Pass);
    }
}
