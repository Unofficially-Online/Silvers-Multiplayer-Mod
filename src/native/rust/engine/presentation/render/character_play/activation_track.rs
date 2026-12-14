//! Identify the asking body during activation and otherwise fall back to the current Move.
use x4::c::Opaque;
use x4::{Address, float, guard, image};

use super::state::{bump, on_worker, sync};
use super::types::{Activate, PLAYER, PLAYER_MOVE, UNKNOWN};
use super::{c_api as c, hooks_arm, x4_needs as facts};

/// Mark only the worker's activation. Nested calls and abnormal exits both restore the outer NPC.
pub fn activate(npc: Opaque, args: [u64; 7]) -> u64 {
    let original = c::activation_override()
        .unwrap_or_else(|| image::address(facts::ACTIVATE).as_c_fn::<Activate>().expect("NPC activation"));
    let [a, b, d, e, f, g, h] = args;
    let call = || original(npc, a, b, d, e, f, g, h);
    if !on_worker() {
        return call();
    }
    let outer = c::activating();
    c::set_activating(npc);
    bump(&c::activations);
    guard::finally(call, || c::set_activating(outer))
}

/// Return a portable identity for the row or zero without a known asker.
pub fn identity() -> u64 {
    let npc = c::activating();
    if npc.is_null() {
        return if c::inside_move() != 0 { c::moving_npc() } else { 0 };
    }
    facts::runtime(Address::new(npc.value())).map_or(0, |id| c::identity_key(id, &mut 0))
}

/// A player Move bypasses the ancestor walk. Outside Move and activation there is no level.
pub fn level() -> i32 {
    let mut object = c::activating();
    if object.is_null() {
        if c::inside_move() == 0 {
            return UNKNOWN;
        }
        object = c::moving_body();
        if object.is_null() {
            return UNKNOWN;
        }
        if c::moving_site() == PLAYER_MOVE {
            return PLAYER;
        }
    }
    facts::attention(Address::new(object.value())).unwrap_or(UNKNOWN)
}

/// An activation-specific threshold overrides the general one only while positive.
pub fn far(level: i32) -> bool {
    let rule = if !c::activating().is_null() && c::near_activation.get() > 0 {
        c::near_activation.get()
    } else {
        c::near.get()
    };
    rule > 0 && (0..=11).contains(&level) && level < rule
}

/// The player and level eleven share the last counter in the original table.
pub fn bucket(level: i32) -> u32 {
    match level {
        PLAYER => 12,
        ..0 => 0,
        n => n as u32 + 1,
    }
}

/// Reject unordered and out-of-range thresholds before truncating toward zero.
pub fn set_activation(requested: f64) -> bool {
    if !(0.0..=11.0).contains(&requested) {
        return false;
    }
    c::near_activation.set(float::to_i32_c(requested));
    true
}

/// Update an armed synchronous session immediately, dropping the rule if the hook is unavailable.
pub fn set_near(requested: f64) -> bool {
    if !(0.0..=11.0).contains(&requested) {
        return false;
    }
    c::near.set(float::to_i32_c(requested));
    if c::installed.get() != 0 && sync() {
        hooks_arm::activation(c::near.get() > 0);
        if c::near.get() > 0 && c::activate_installed.get() == 0 {
            c::near.set(0);
            return false;
        }
    }
    true
}
