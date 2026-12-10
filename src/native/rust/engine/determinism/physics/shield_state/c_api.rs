//! What the C unit sees of the shield state while C code still calls it (tools/dev/rust_shell.py).
use core::ffi::{c_char, c_int};

use x4::Address;
use x4::c::{flag, refer, refer_slice, slice_mut};

use super::full_compute::{Shield, full_at};
use super::state::STATE;
use super::{lua_export, pins_verify, refresh_apply, shield_read};

/// The census text's buffer size in C (`char out[192]`; every caller passes 192 bytes).
const TEXT_BYTES: usize = 192;

/// The caller's text buffer, or None for C's NULL (C faults on it only when it writes the text).
fn text_buffer<'a>(out: *mut c_char) -> Option<&'a mut [u8]> {
    if out.is_null() { None } else { Some(slice_mut(out.cast::<u8>(), TEXT_BYTES)) }
}

/// A pointer at `at` into `value` by the probe's guarded sample read (core/gate.c); false when unreadable.
pub fn sample_address(at: Address, value: &mut Address) -> bool {
    sample_read_address(at, value) != 0
}

/// Eight bytes at `at` into `value` by the guarded sample read; false when unreadable.
pub fn sample_u64(at: Address, value: &mut u64) -> bool {
    sample_read_u64(at, value) != 0
}

/// Four bytes at `at` into `value` by the guarded sample read; false when unreadable.
pub fn sample_u32(at: Address, value: &mut u32) -> bool {
    sample_read_u32(at, value) != 0
}

/// The three modifier factors at `at` (one 12-byte read) by the guarded sample read; false when unreadable.
pub fn sample_factors(at: Address, factors: &mut [u32; 3]) -> bool {
    sample_read_factors(at, factors) != 0
}

/// The world hash has captured at least once (session/world_hash's scan count).
pub fn world_hash_scanned() -> bool {
    world_hash_scanned_c() != 0
}

/// C's shield_full_at: the arguments as C passes them, the maximum into `max_out` when full (C writes it there
/// unchecked: a NULL `max_out` faults as C's).
#[allow(clippy::too_many_arguments)]
fn full_at_c(
    value: f64,
    changed: f64,
    maximum: f64,
    delay: f64,
    rate: f32,
    factor: f32,
    count: u64,
    mods: *const f32,
    now: f64,
    max_out: *mut f64,
) -> c_int {
    let modifiers = refer_slice(mods, 3);
    let shield = Shield {
        value,
        changed,
        maximum,
        delay,
        rate,
        factor,
        generators: count,
        modifiers: [modifiers[0], modifiers[1], modifiers[2]],
    };
    match full_at(&shield, now) {
        Some(max) => {
            slice_mut(max_out, 1)[0] = max;
            1
        }
        None => 0,
    }
}

x4::c_api! {
    module "determinism/physics/shield_state" prefix x4shield;
    state {
        shield_refresh_calls: u64 = STATE.refresh_calls;
        shield_refresh_failures: u64 = STATE.refresh_failures;
        shield_refresh_verified: c_int = STATE.refresh_verified;
        shield_canonical: c_int = STATE.canonical;
        shield_canonical_count: u64 = STATE.canonical_count;
        shield_canonical_now: f64 = STATE.canonical_now;
    }
    functions {
        fn shield_refresh_native(object: Address) -> c_int = flag(refresh_apply::refresh(object));
        fn shield_canonical_pins() -> c_int = flag(pins_verify::canonical_pins());
        fn shield_full_at(value: f64, changed: f64, maximum: f64, delay: f64, rate: f32, factor: f32, count: u64,
                          mods: *const f32, now: f64, max_out: *mut f64) -> c_int =
            full_at_c(value, changed, maximum, delay, rate, factor, count, mods, now, max_out);
        fn shield_state(object: Address, out: *mut c_char) -> c_int =
            flag(shield_read::shield_state(object, text_buffer(out)));
        fn shield_state_at(object: Address, out: *mut c_char, now: *const f64) -> c_int =
            flag(shield_read::shield_state_at(object, text_buffer(out), refer(now).copied()));
    }
    lua {
        lua_world_hash_shields = lua_export::world_hash_shields;
        lua_world_hash_shields_status = lua_export::world_hash_shields_status;
    }
    imports {
        fn sample_read_address(at: Address, value: &mut Address) -> c_int = "sample_read(at, value, 8)";
        fn sample_read_u64(at: Address, value: &mut u64) -> c_int = "sample_read(at, value, 8)";
        fn sample_read_u32(at: Address, value: &mut u32) -> c_int = "sample_read(at, value, 4)";
        fn sample_read_factors(at: Address, factors: &mut [u32; 3]) -> c_int = "sample_read(at, factors, 12)";
        fn world_hash_scanned_c() -> c_int = "world_hash_scans != 0";
    }
}
