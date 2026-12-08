//! Phantom players, a measurement switch, DEFAULT OFF (native_gate_phantom_players): up to 16 more view points, each
//! riding one object of its route and moving to the route's next stop every `hop` ticks, phantom k `k * stagger`
//! ticks ahead. Identical on every client: saved IDs, a function of the tick, and simulation state.
use core::ffi::c_void;
use core::ptr::null_mut;

use x4::call::{self, RegistryFind};
use x4::data::{component, universe_id, universe_id_map};
use x4::{bridge, image, mem, os};

use crate::evaluate::zone_of;
use crate::neighbours::*;
use crate::state::*;

/// Lookup mode the registry takes for a runtime ID.
const REGISTRY_BY_RUNTIME: u32 = 4;
const HOP_MAX: f64 = 1_000_000.0;

/// The live object of a saved ID through the component registry, its runtime ID checked.
pub fn extra_engine_lookup(saved: u64, runtime: &mut u64) -> *mut c_void {
    if *runtime == 0 {
        *runtime = x4vp_c_reverse(saved);
    }
    if *runtime == 0 {
        return null_mut();
    }
    let map = match mem::read::<*mut c_void>(image::p(universe_id::global::MAP.rva)) {
        Some(m) if !m.is_null() => m,
        _ => return null_mut(),
    };
    let find: RegistryFind = call::function(&universe_id_map::function::FIND);
    let object = find(map, *runtime, REGISTRY_BY_RUNTIME);
    if object.is_null() {
        return null_mut();
    }
    match mem::read_at::<u64>(object.cast(), component::RUNTIME_ID.offset) {
        Some(id) if id == *runtime => object,
        _ => null_mut(),
    }
}

/// The C-ABI form view_extra_lookup holds by default.
pub extern "C" fn extra_engine_lookup_c(saved: u64, runtime: *mut u64) -> *mut c_void {
    let mut r = x4::mem::read::<u64>(runtime.cast()).unwrap_or(0);
    let object = extra_engine_lookup(saved, &mut r);
    x4::mem::own_store_u64(runtime.cast(), 0, r);
    object
}

fn integral_in(value: f64, low: f64, high: f64) -> bool {
    value.is_finite() && value >= low && value <= high && x4::float::floor(value) == value
}

/// gate.view_phantoms(hop, stagger), then gate.view_phantom_route("id,id,..") once per phantom player.
pub fn arm(hop: f64, stagger: f64) -> bool {
    if view_installed.get() == 0
        || view_mode.get() != VIEW_PLAYERS
        || bridge::tick() != 0
        || os::thread_id() != bridge::ui_thread()
        || !integral_in(hop, 1.0, HOP_MAX)
        || !integral_in(stagger, 0.0, HOP_MAX)
    {
        return false;
    }
    view_extra_routes.fill(ExtraRoute::ZERO);
    view_extra_points.fill(null_mut());
    view_extra_players.set(0);
    view_extra_count.set(0);
    view_extra_moves.set(0);
    view_extra_gone.set(0);
    view_extra_hop.set(hop as u32);
    view_extra_stagger.set(stagger as u32);
    true
}

pub fn route(saved: *const u64, stops: u32) -> bool {
    let stops = stops as usize;
    if view_extra_hop.get() == 0
        || bridge::tick() != 0
        || os::thread_id() != bridge::ui_thread()
        || stops == 0
        || stops > VIEW_EXTRA_STOPS
        || view_extra_players.get() as usize >= VIEW_EXTRA_MAX
    {
        return false;
    }
    let saved = x4::ffi::slice(saved, stops);
    if saved.len() != stops || saved.contains(&0) {
        return false;
    }
    let mut r = ExtraRoute::ZERO;
    r.saved[..stops].copy_from_slice(saved);
    r.stops = stops as u32;
    view_extra_routes.set_at(view_extra_players.get() as usize, r);
    view_extra_players.bump();
    true
}

/// The phantom players' ships of this tick; true for another set or zone than the last latch (the former set
/// then goes to prev).
pub fn latch(
    tick: u64,
    prev: &mut [*mut c_void; VIEW_EXTRA_MAX],
    prev_ids: &mut [u64; VIEW_EXTRA_MAX],
    prev_n: &mut u32,
) -> bool {
    let mut points = [null_mut::<c_void>(); VIEW_EXTRA_MAX];
    let mut zones = [null_mut::<c_void>(); VIEW_EXTRA_MAX];
    let mut ids = [0u64; VIEW_EXTRA_MAX];
    let mut n = 0usize;
    for k in 0..view_extra_players.get() as usize {
        let mut r = view_extra_routes.at(k);
        let stops = u64::from(r.stops);
        let stop = (((tick.wrapping_add(k as u64 * u64::from(view_extra_stagger.get())))
            / u64::from(view_extra_hop.get()))
            % stops) as usize;
        let mut object: *mut c_void = null_mut();
        let mut tries = 0u64;
        while tries < stops && object.is_null() {
            let at = ((stop as u64 + tries) % stops) as usize;
            let lookup = view_extra_lookup.get().unwrap_or(extra_engine_lookup_c);
            object = lookup(r.saved[at], &mut r.runtime[at]);
            tries += 1;
        }
        view_extra_routes.set_at(k, r);
        let id = if object.is_null() {
            None
        } else {
            mem::read_at::<u64>(object.cast(), component::RUNTIME_ID.offset)
        };
        let Some(id) = id else {
            view_extra_gone.bump();
            continue;
        };
        points[n] = object;
        ids[n] = id;
        zones[n] = zone_of(object);
        n += 1;
    }
    let mut changed = n != view_extra_count.get() as usize;
    let mut i = 0;
    while i < n && !changed {
        changed = points[i] != view_extra_points.at(i) || zones[i] != view_extra_zone.at(i);
        i += 1;
    }
    *prev_n = 0;
    if changed {
        *prev = view_extra_points.load();
        *prev_ids = view_extra_ids.load();
        *prev_n = view_extra_count.get();
        view_extra_moves.bump();
    }
    for i in 0..n {
        view_extra_points.set_at(i, points[i]);
        view_extra_ids.set_at(i, ids[i]);
        view_extra_zone.set_at(i, zones[i]);
    }
    view_extra_count.set(n as u32);
    changed
}
