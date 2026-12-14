//! The cursor read: is this cursor steering, and X4's own cursor read run once more with X4's bytes put back.
use x4::data::xin_base::proposed as xin;
use x4::data::{input, player_input};
use x4::guard::{Filter, catch};
use x4::{Address, image, math};

use super::c_api::{pnat_base, pstk_cursor_run};
use super::state::STATE;

/// The input object's bytes read at once, from mouse_input_switch to flight_input_on (C's b[0x10] at +0x9053).
const BLOCK_BYTES: usize = xin::FLIGHT_INPUT_ON - xin::MOUSE_INPUT_SWITCH + 1;
/// Bytes between X4's three cursor outputs (three f32 in a row).
const FLOAT_BYTES: usize = 4;

/// The byte of the block at an input object field (offset from the block's start).
fn block_byte(block: &[u8; BLOCK_BYTES], field: usize) -> u8 {
    block[field - xin::MOUSE_INPUT_SWITCH]
}

/// Whether X4's input object says cursor steering is on (pfresh_mode).
fn cursor_steering() -> bool {
    let Some(input) = image::address_in(pnat_base(), input::global::MANAGER.rva).read::<Address>() else {
        return false;
    };
    if input.is_null() {
        return false;
    }
    let Some(block) = input.offset(xin::MOUSE_INPUT_SWITCH).read::<[u8; BLOCK_BYTES]>() else {
        return false;
    };
    let Some(over) = input.offset(xin::STEERING_OVERRIDE).read::<u8>() else {
        return false;
    };
    block_byte(&block, xin::MOUSE_INPUT_SWITCH) != 0
        && (block_byte(&block, xin::MOUSE_STEERING_MODE_A) != 0
            || block_byte(&block, xin::MOUSE_STEERING_MODE_B) != 0)
        && block_byte(&block, xin::FLIGHT_INPUT_ON) != 0
        && (block_byte(&block, xin::MOUSE_STEERING_BLOCKER) == 0 || over != 0)
}

/// The controller of the last cursor read still has its vtable, and the input says cursor steering.
fn controller_ready() -> bool {
    let controller = STATE.controller.get();
    if controller.is_null() {
        return false;
    }
    match controller.read::<Address>() {
        Some(vtable) if vtable == STATE.vtable.get() => cursor_steering(),
        _ => false,
    }
}

/// X4's cursor outputs: C's `volatile float *out = PNAT_F32(0x2f4b738)`, taken once.
fn outputs() -> Address {
    image::address_in(pnat_base(), player_input::global::CURSOR_STEERING_OUTPUT.rva)
}

/// The three floats of X4's cursor outputs, read in index order (C: three volatile loads).
fn cursor_load(out: Address) -> [f32; 3] {
    [0, 1, 2].map(|i| out.offset(FLOAT_BYTES * i).load_plain::<f32>())
}

/// X4's cursor read run again for its three outputs, X4's bytes put back after; the fresh values when finite.
/// A fault in X4's read turns the module off (pfresh_cursor).
pub fn cursor_read() -> Option<[f32; 3]> {
    let out = outputs();
    if !controller_ready() {
        return None;
    }
    let controller = STATE.controller.get();
    let kept = cursor_load(out);
    let mut fresh = [0.0f32; 3];
    let ran = catch(Filter::AccessViolation, || {
        pstk_cursor_run(controller, 0);
        fresh = cursor_load(out);
    });
    if ran.is_err() {
        STATE.on.set(false);
        STATE.why.set(x4::state::CText::of(c"fault"));
    }
    for (i, value) in kept.into_iter().enumerate() {
        out.offset(FLOAT_BYTES * i).store_plain::<f32>(value);
    }
    if ran.is_ok() && fresh.iter().all(|&v| math::isfinite(f64::from(v))) { Some(fresh) } else { None }
}
