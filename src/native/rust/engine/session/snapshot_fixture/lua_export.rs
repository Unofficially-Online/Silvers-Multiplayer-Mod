//! Probe methods to configure the fixture, enroll a ship and inspect its first navigation call.
use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api as c;
use super::types::ACTORS;
use super::{manifest_decode, status_write, x4_needs};

/// A reload bypasses the pins but still requires exactly the original manifest.
pub fn fixture(lua: &mut Lua) -> i32 {
    let text = lua.text(1);
    let pins = c::configured.get() != 0 || x4_needs::pins();
    let accepted = pins && text.is_some_and(manifest_decode::arm);
    lua.push_flag(accepted);
    1
}

/// Lua actor numbers are whole, finite and one-based.
fn valid(number: f64) -> bool {
    math::isfinite(number) && (1.0..=ACTORS as f64).contains(&number) && math::floor(number) == number
}

/// Return nil before binding, for a refused UI, or for any invalid actor.
pub fn actor(lua: &mut Lua) -> i32 {
    let number = lua.number(1);
    if c::accept_ui() == 0 || c::bound.get() != ACTORS as u32 || !valid(number) {
        lua.push_nil();
        return 1;
    }
    let mut out = [0; 768];
    let length = status_write::actor(&mut Row::begin(&mut out), float::to_u32_c(number) as usize - 1);
    lua.push_text(&out[..length]);
    1
}

/// Parse the runtime ID from up to twenty decimal digits with overflow checked at every digit.
fn runtime(text: &[u8]) -> Option<u64> {
    if text.is_empty() || text.len() > 20 {
        return None;
    }
    text.iter().try_fold(0u64, |value, &byte| {
        let digit = byte.checked_sub(b'0')?;
        if digit > 9 {
            return None;
        }
        value.checked_mul(10)?.checked_add(u64::from(digit))
    })
}

/// Every failed enrolment, including malformed input, increments the fixture failure count once.
pub fn enroll(lua: &mut Lua) -> i32 {
    let number = lua.number(1);
    let text = lua.text(2);
    let ok = c::accept_ui() != 0
        && c::active() != 0
        && valid(number)
        && text.and_then(runtime).is_some_and(|id| manifest_decode::enroll(float::to_u32_c(number), id));
    if !ok {
        c::failure();
    }
    lua.push_flag(ok);
    1
}
