//! What an actor slot holds, and the number it feeds into the RNG seed.
use super::c_api;
use super::types::{
    ActorRole, CAPACITY, DOCK_FIRST, DOCK_LAST, DYNAMIC_FIRST, DYNAMIC_IDENTITY_BIT, FIXTURE_COUNT,
};

/// Returns slot `actor`'s role; a dynamic slot counts only while the fixture holds a handle for it.
pub fn role(actor: u32) -> ActorRole {
    match actor {
        1..=FIXTURE_COUNT => ActorRole::FIXTURE_SHIP,
        DOCK_FIRST..=DOCK_LAST => ActorRole::DOCK_ANCHOR,
        DYNAMIC_FIRST..=CAPACITY if dynamic_handle(actor) != 0 => ActorRole::DYNAMIC_SHIP,
        _ => ActorRole::NONE,
    }
}

/// Tells whether slot `actor` holds a ship (a fixture ship or a reserved dynamic one).
pub fn is_ship(actor: u32) -> bool {
    matches!(role(actor), ActorRole::FIXTURE_SHIP | ActorRole::DYNAMIC_SHIP)
}

/// Tells whether slot `actor` is a dock anchor.
pub fn is_dock(actor: u32) -> bool {
    role(actor) == ActorRole::DOCK_ANCHOR
}

/// Tells whether a number from Lua is a whole slot number that holds a ship.
pub fn number_is_ship(actor: f64) -> bool {
    let whole_slot = x4::math::isfinite(actor)
        && actor >= 1.0
        && actor <= f64::from(CAPACITY)
        && x4::float::floor(actor) == actor;
    whole_slot && is_ship(x4::float::to_u32_c(actor))
}

/// Returns the slot's input to the RNG seed: a dynamic ship's handle with the top bit set, else the slot number.
pub fn rng_identity(actor: u32) -> u64 {
    if role(actor) == ActorRole::DYNAMIC_SHIP {
        // The handle is read a second time here, as the C does.
        return DYNAMIC_IDENTITY_BIT | dynamic_handle(actor);
    }
    u64::from(actor)
}

/// Reads the construction fixture's handle for dynamic slot `actor` (0: not reserved).
fn dynamic_handle(actor: u32) -> u64 {
    c_api::dynamic_ship_handle(actor - DYNAMIC_FIRST)
}
