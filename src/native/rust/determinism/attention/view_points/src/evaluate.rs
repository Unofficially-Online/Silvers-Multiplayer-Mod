//! One object's attention from the view points: X4's own slot-703 implementation runs once per view point with the
//! shadow universe (whose player object is the view point and whose camera list is empty) and the highest level
//! wins, as X4's rules combine viewers.
use core::ffi::{c_int, c_void};
use core::ptr::null_mut;
use core::sync::atomic::Ordering;

use x4::call::{self, ComputeAttention, SetAttention};
use x4::data::{component, universe};
use x4::{Component, bridge, image, mem, os};

use crate::neighbours::*;
use crate::sites::{VIEW_PAGE_SHADOW, VIEW_PAGE_UNIVERSE, VIEW_UNIVERSE};
use crate::state::*;
use crate::{filters, rows};

/// A view point evaluates at least this, as X4's own player's ship does (Ship::ComputeAttention: 9 for the ship
/// carrying the player).
pub const VIEW_POINT_FLOOR: c_int = 9;
/// Ancestor chains are followed at most this deep.
/// Parents looked at for a zone or a sector.
const CLASS_SEARCH_DEPTH: usize = 16;
const CHAIN_DEPTH: usize = 17;
/// The shadow universe's player object field.
const SHADOW_PLAYER: usize = VIEW_PAGE_SHADOW + universe::PLAYER.offset;

/// The live g_Universe (null before the game made it).
pub fn live_universe() -> *mut u8 {
    // Read as X4's own code reads it: a plain load of the global (C: *(unsigned char*volatile*)X4P(VIEW_UNIVERSE)).
    x4::mem::image_load_ptr(image::p(VIEW_UNIVERSE))
}

/// The live player object (+0x230 of the universe), null when unreadable.
pub fn live_player() -> *mut c_void {
    let universe = live_universe();
    if universe.is_null() {
        return null_mut();
    }
    mem::read_at::<*mut c_void>(universe, universe::PLAYER.offset).unwrap_or(null_mut())
}

pub fn roll() {
    if view_tick.get() == bridge::tick() {
        return;
    }
    view_tick.set(bridge::tick());
    view_frame_calls.set(0);
    view_frame_evaluations.set(0);
    view_frame_differ.set(0);
    view_frame_levels.fill(0);
}

fn page_slot_set(value: u64) {
    mem::own_store_u64(view_page.get(), VIEW_PAGE_UNIVERSE, value);
}

fn page_slot() -> u64 {
    mem::own_load_u64(view_page.get(), VIEW_PAGE_UNIVERSE)
}

fn shadow_player_set(player: *mut c_void) {
    mem::own_store_u64(view_page.get(), SHADOW_PLAYER, player as u64);
}

fn shadow_player() -> *mut c_void {
    mem::own_load_u64(view_page.get(), SHADOW_PLAYER) as *mut c_void
}

fn shadow_address() -> u64 {
    view_page.get().wrapping_add(VIEW_PAGE_SHADOW) as u64
}

/// One object's attention with the shadow universe, once per view point (none: once without a viewer).
pub fn evaluate(native: ComputeAttention, object: *mut c_void) -> c_int {
    let saved_slot = page_slot();
    let saved_player = shadow_player();
    let mut points = [null_mut::<c_void>(); VIEW_MAX];
    let mut n = 0usize;
    if view_latched.get() != 0 {
        n = view_count.get() as usize;
        points = view_points.load();
    } else {
        let p = live_player();
        if !p.is_null() {
            points[0] = p;
            n = 1;
        }
    }
    let mut best = 0;
    let mut counted = 0u32;
    view_depth.bump();
    if x4vp_c_vcam_shown() != 0 {
        x4vp_c_vcam_anchors();
    }
    page_slot_set(shadow_address());
    for (i, &point) in points.iter().enumerate().take(n) {
        if x4vp_c_hyb_point_counts(i as u32, Component::from_ptr(object)) == 0 {
            continue;
        }
        shadow_player_set(point);
        page_slot_set(shadow_address());
        let mut r = native(object);
        view_evaluations.bump();
        view_frame_evaluations.bump();
        counted += 1;
        if point == object && r < VIEW_POINT_FLOOR {
            r = VIEW_POINT_FLOOR;
            view_point_floors.bump();
        }
        if r > best {
            best = r;
        }
    }
    let mut i = 0usize;
    while view_latched.get() != 0 && i < view_extra_count.get() as usize {
        let point = view_extra_points.at(i);
        let id = mem::read_at::<u64>(point.cast(), component::RUNTIME_ID.offset);
        if id.is_some_and(|id| id == view_extra_ids.at(i)) {
            shadow_player_set(point);
            page_slot_set(shadow_address());
            let mut r = native(object);
            view_evaluations.bump();
            view_frame_evaluations.bump();
            counted += 1;
            if point == object && r < VIEW_POINT_FLOOR {
                r = VIEW_POINT_FLOOR;
                view_point_floors.bump();
            }
            if r > best {
                best = r;
            }
        }
        i += 1;
    }
    if counted == 0 {
        shadow_player_set(null_mut());
        page_slot_set(shadow_address());
        best = native(object);
        view_evaluations.bump();
        view_frame_evaluations.bump();
    }
    view_depth.drop_one();
    shadow_player_set(saved_player);
    page_slot_set(saved_slot);
    best
}

pub fn attention_locked(native: ComputeAttention, object: *mut c_void) -> c_int {
    let universe = live_universe();
    if view_depth.get() == 0 {
        page_slot_set(universe as u64); // the live universe between evaluations
    }
    if view_active.load(Ordering::SeqCst) == 0 {
        return native(object);
    }
    roll();
    view_calls.bump();
    view_frame_calls.bump();
    if view_rows_armed.get() != 0 {
        rows::caller_note();
    }
    if view_trigger_mode.get() != 0 && !bridge::loading() {
        let mut kept = 0;
        if filters::trigger_apply(object, filters::trigger_match(rows::trigger()), &mut kept) {
            return kept;
        }
    }
    if view_ui_mode.get() != 0 && !bridge::loading() {
        let mut kept = 0;
        if filters::ui_apply(object, &mut kept) {
            return kept;
        }
    }
    let mut result = evaluate(native, object);
    let mut camera = -1;
    let evaluated = result;
    if view_mode.get() == VIEW_OBSERVE {
        let saved = page_slot();
        page_slot_set(universe as u64);
        camera = native(object);
        page_slot_set(saved);
        if camera != result {
            view_differ.bump();
            view_frame_differ.bump();
            if view_first_differ.get() == 0 {
                view_first_differ.set(bridge::tick());
            }
        }
        result = camera;
    }
    if view_rows_armed.get() != 0 {
        rows::row_note(object, evaluated, camera);
    }
    let level = if result >= 0 && (result as usize) < VIEW_LEVELS { result as usize } else { 0 };
    view_frame_levels.bump_at(level);
    result
}

/// The rewritten slot-703 call. One recursive lock serializes every evaluation (the page slot and the shadow
/// player are shared); calls off the MoveWorker are counted (loading may compute attention elsewhere).
pub fn attention(object: *mut c_void) -> c_int {
    let native: ComputeAttention = call::vtable_entry_of_live(object, component::slot::COMPUTE_ATTENTION);
    view_lock.with(|| {
        if os::thread_id() != bridge::ui_thread() {
            view_foreign.fetch_add(1, Ordering::SeqCst);
        }
        attention_locked(native, object)
    })
}

/// The component itself or its first ancestor of a class (zone, sector); null when none.
pub fn class_of(object: *mut c_void, class_id: c_int) -> *mut c_void {
    let mut at = Component::from_ptr(object);
    for _ in 0..CLASS_SEARCH_DEPTH {
        let Some(component) = at else { break };
        match component.is_class(class_id) {
            None => break,
            Some(true) => return component.as_c(),
            Some(false) => at = component.parent(),
        }
    }
    null_mut()
}

/// The zone of a component, for the latch's change test; null when none.
pub fn zone_of(object: *mut c_void) -> *mut c_void {
    class_of(object, x4::data::zone::CLASS_ID)
}

fn set_attention_function() -> SetAttention {
    match view_set_attention_override.get() {
        Some(f) => f,
        None => call::function(&component::function::SET_ATTENTION),
    }
}

/// SetAttention(component, 1) as the gate's own refresh: never a client-local scope (native_gate_view_ui).
fn recompute(component: Component) {
    view_refreshing.bump();
    set_attention_function()(component.as_c(), 1);
    view_refreshing.drop_one();
}

/// Recompute a component and every ancestor that keeps its own level, bottom-up as X4 propagates (an ancestor
/// without its own level is skipped: SetAttention(x, 1) would set it to 1).
pub fn refresh_chain(object: *mut c_void) {
    let mut at = Component::from_ptr(object);
    for _ in 0..CHAIN_DEPTH {
        let Some(component) = at else { return };
        let Some(keeps) = component.in_universe() else { return };
        if keeps != 0 {
            recompute(component);
            view_refreshes.bump();
        }
        at = component.parent();
    }
}

/// The latched view points and the live phantom players' ships.
fn latched_points(points: &mut [*mut c_void; VIEW_MAX + VIEW_EXTRA_MAX]) -> usize {
    let mut n = 0usize;
    view_lock.plain(|| {
        if view_latched.get() == 0 {
            return;
        }
        for i in 0..(view_count.get() as usize).min(VIEW_MAX) {
            points[n] = view_points.at(i);
            n += 1;
        }
        for i in 0..(view_extra_count.get() as usize).min(VIEW_EXTRA_MAX) {
            let ship = view_extra_points.at(i);
            if Component::from_ptr(ship).and_then(Component::runtime_id) == Some(view_extra_ids.at(i)) {
                points[n] = ship;
                n += 1;
            }
        }
    });
    n
}

/// True when object is a latched view point or one of its ancestors, as X4 asks of its player.
pub fn point_chain_has(object: *const c_void) -> bool {
    let mut points = [null_mut::<c_void>(); VIEW_MAX + VIEW_EXTRA_MAX];
    let n = latched_points(&mut points);
    for &point in &points[..n] {
        let mut at = Component::from_ptr(point);
        for _ in 0..CHAIN_DEPTH {
            let Some(component) = at else { break };
            if component.ptr().cast_const().cast() == object {
                return true;
            }
            at = component.parent();
        }
    }
    false
}

/// The new parent's chain, top-down: each ancestor that keeps its own level recomputed before the ones below it.
pub fn raise_chain(parent: *mut u8) {
    let mut chain = [None::<Component>; CHAIN_DEPTH];
    let mut n = 0usize;
    let mut at = Component::from_ptr(parent);
    while let Some(component) = at {
        if n == CHAIN_DEPTH {
            break;
        }
        chain[n] = Some(component);
        n += 1;
        at = component.parent();
    }
    for component in chain[..n].iter().rev().flatten() {
        if component.in_universe().is_some_and(|keeps| keeps != 0) {
            recompute(*component);
        }
    }
}

/// The rewritten call in ConnectTo: SetAttention(object, level) after the re-parent; a view point's (or an
/// ancestor's) new parent chain is raised first.
pub fn connect_attention(object: *mut c_void, level: c_int) {
    view_connect_calls.fetch_add(1, Ordering::SeqCst);
    let ours = || {
        level == 1
            && view_connect_on.get() != 0
            && view_mode.get() == VIEW_PLAYERS
            && view_active.load(Ordering::SeqCst) != 0
            && !object.is_null()
            && point_chain_has(object)
    };
    if ours() {
        let parent = mem::read_at::<*mut u8>(object.cast(), component::PARENT.offset);
        if let Some(parent) = parent.filter(|p| !p.is_null()) {
            raise_chain(parent);
            view_connect_raises.fetch_add(1, Ordering::SeqCst);
        }
    }
    set_attention_function()(object, level);
    if level == 1
        && view_after_connect.get().is_some()
        && view_connect_on.get() != 0
        && view_mode.get() == VIEW_PLAYERS
        && view_active.load(Ordering::SeqCst) != 0
        && !object.is_null()
        && point_chain_has(object)
    {
        if let Some(after) = view_after_connect.get() {
            after(object);
        }
    }
}
