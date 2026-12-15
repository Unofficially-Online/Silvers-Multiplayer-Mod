//! Fixture registration by runtime ID and the probe's sample row.
use x4::c::Opaque;
use x4::data::component_registry;
use x4::lua::Lua;
use x4::{Address, Row, float, gate, math, pin_ok, registry};

use super::types::SLOTS;
use super::{c_api, samples_find};

/// Read the map without a guard, calling Find only when a map is present.
fn lookup(id: u64) -> Opaque {
    let map = registry::map_loaded();
    if map.is_null() {
        return Opaque::NULL;
    }
    let object = registry::find_in(map, id, registry::FIND_MODE_COMPONENT);
    Opaque::of_value(object.map_or(Address::NULL, Address::of).value())
}

/// Check the probe's three numbers before touching the registry and its pinned lookup.
pub fn register(lua: &mut Lua) -> i32 {
    let number = lua.number(1);
    let actor = lua.number(2);
    let slot = lua.number(3);
    let valid = gate::active()
        && c_api::INSTALLED.get() != 0
        && gate::on_frame_thread()
        && number.is_finite()
        && (1.0..=2_199_023_255_551.0).contains(&number)
        && math::floor(number) == number
        && c_api::ship_number(actor) != 0
        && (1.0..=SLOTS as f64).contains(&slot)
        && math::floor(slot) == slot
        && pin_ok(&component_registry::proposed::pin::FIND_20);
    let registered = valid && {
        let id = float::to_u64_c(number);
        samples_find::register(lookup(id), id, float::to_u32_c(actor), float::to_u32_c(slot))
    };
    lua.push_flag(registered);
    1
}

/// Return the four fields even for an empty slot when the caller and indices are valid.
pub fn sample(lua: &mut Lua) -> i32 {
    if lua.number(1) == 0.0 && lua.text(1) == Some(b"move_samples") {
        return super::move_index::command(lua);
    }
    let actor = lua.number(1);
    let slot = lua.number(2);
    if c_api::INSTALLED.get() == 0
        || !gate::on_frame_thread()
        || c_api::ship_number(actor) == 0
        || slot < 1.0
        || slot > SLOTS as f64
        || math::floor(slot) != slot
    {
        lua.push_nil();
        return 1;
    }
    let gun = c_api::sample(float::to_u32_c(actor) as usize - 1, float::to_u32_c(slot) as usize - 1);
    let mut out = [0; 256];
    let mut row = Row::begin(&mut out);
    row.u64("tick", gun.fields().tick.get());
    row.u64("calls", gun.fields().calls.get());
    row.hex64("rng_before", gun.fields().rng_before.get());
    row.hex64("rng_after", gun.fields().rng_after.get());
    let length = row.length() as usize;
    lua.push_text(&out[..length]);
    1
}
