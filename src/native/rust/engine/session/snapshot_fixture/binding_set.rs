//! Validate all twelve actors before changing any of the gate's registration tables.
use x4::Address;

use super::c_api::{self as c, Finder};
use super::types::{ACTORS, BARE, DRIFT, NAV, UNSET, VIEWS, View};
use super::{actors_verify, status_write, x4_needs};

/// A session captures every view, even those a joiner will refuse.
pub fn capture(find: Finder, mut save: impl FnMut(usize, u8)) -> bool {
    if c::configured.get() == 0 || c::bound.get() != ACTORS as u32 || !find.has_map() {
        return false;
    }
    for i in 0..ACTORS {
        save(i, actors_verify::view(i, find).kind as u8);
    }
    true
}

/// A view's name for the package and boundary diagnostics.
pub fn name(kind: u32) -> x4::CText {
    if kind < VIEWS { c::view_name(kind) } else { x4::CText::of(c"invalid") }
}

/// At a join the actor must have exactly the session's view, including unpiloted wrecks.
fn verify(i: usize, find: Finder, joining: bool) -> Option<View> {
    c::attempt_actor.set(i as u32 + 1);
    c::stage(c"bind_registered");
    if !c::component(i).is_null() || c::registered_id(i) != 0 {
        return None;
    }
    let view = if joining {
        c::stage(c"bind_joiner_view");
        let want = c::join_view(i as u32);
        let have = actors_verify::view(i, find);
        if have.kind != want || !matches!(have.kind, NAV | DRIFT | BARE) {
            status_write::mismatch(want, have.kind);
            return None;
        }
        have
    } else {
        c::stage(c"bind_actor");
        View { kind: NAV, slots: actors_verify::native(i, find)? }
    };
    c::stage(c"bind_duplicate");
    for j in 0..i {
        if c::object(i) == c::object(j) || c::runtime(i) == c::runtime(j) {
            return None;
        }
    }
    Some(view)
}

/// The main thread changes the registration tables without touching the engine's models.
fn register(i: usize, view: View) {
    c::set_component(i, c::object(i));
    c::set_id(i, c::runtime(i));
    c::set_dead(i, u8::from(view.slots.is_null()));
    c::set_view(i, view.kind as u8);
    if view.slots != Address::NULL {
        if c::agent_installed() != 0 {
            c::set_agent(i, x4_needs::agent(view.slots));
        }
        if c::flight_installed() != 0 {
            c::set_flight_agent(i, x4_needs::agent(view.slots));
        }
    }
}

/// Bind at the admission tick, zero on a new session.
pub fn bind(find: Finder) -> bool {
    if c::configured.get() == 0 {
        return true;
    }
    let base = c::base_tick();
    c::stage(c"bind_guard");
    c::attempt_tick.set(c::issued());
    c::attempt_actor.set(0);
    if c::bound.get() != 0
        || c::failures.get() != 0
        || c::issued() != base
        || c::phase() != 3
        || !find.has_map()
        || c::bound_banks() == 0
    {
        return false;
    }
    let mut views = [View::without_agent(UNSET); ACTORS];
    let mut dead = 0;
    for (i, slot) in views.iter_mut().enumerate() {
        let Some(view) = verify(i, find, base != 0) else {
            return false;
        };
        dead += u32::from(view.kind != NAV);
        *slot = view;
    }
    for (i, view) in views.into_iter().enumerate() {
        register(i, view);
    }
    c::clear_check();
    c::joiner_dead.set(dead);
    c::bound.set(ACTORS as u32);
    c::bound_tick.set(c::issued());
    c::stage(c"bound");
    c::attempt_actor.set(0);
    true
}
