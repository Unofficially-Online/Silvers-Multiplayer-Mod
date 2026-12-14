//! The Lua methods: gate.pick_order(mode[, from, to]), gate.pick_order_status(), gate.pick_order_row(index).
use core::sync::atomic::Ordering;

use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api::{accept_ui, arm};
use super::rows_write::{write_row, write_status};
use super::state::STATE;
use super::types::Mode;
use super::window_set::set_window;

/// Highest index or tick a Lua number names exactly (2^53).
const NUMBER_LIMIT: f64 = 9_007_199_254_740_992.0;
/// Bytes of the status row's buffer (C's `char out[384]`).
const STATUS_BYTES: usize = 384;
/// Bytes of a row's buffer (C's `char out[256]`).
const ROW_BYTES: usize = 256;

/// The mode a Lua text names: 'canonical' or 'observe', else None.
fn mode_named(text: Option<&[u8]>) -> Option<Mode> {
    match text {
        Some(b"canonical") => Some(Mode::CANONICAL),
        Some(b"observe") => Some(Mode::OBSERVE),
        _ => None,
    }
}

/// The number has no fraction (C's `floor(x) == x`).
fn is_whole(value: f64) -> bool {
    float::floor(value) == value
}

/// The first `n` bytes of `out` pushed as text, nil for 0.
fn push_row(lua: &mut Lua, out: &[u8], n: i32) {
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
}

/// gate.pick_order(mode[, from, to]): the row window (when both are finite and `to` > 0) and the arming, before the
/// snapshot load; 1 when armed.
pub fn pick_order(lua: &mut Lua) -> i32 {
    let mode = mode_named(lua.text(1));
    let from = lua.number(2);
    let to = lua.number(3);
    let mut window = true;
    if math::isfinite(from) && math::isfinite(to) && to > 0.0 {
        window = from >= 1.0
            && to >= from
            && to < NUMBER_LIMIT
            && is_whole(from)
            && is_whole(to)
            && set_window(float::to_u64_c(from), float::to_u64_c(to));
    }
    let armed = match mode {
        Some(m) => window && arm(m),
        None => false,
    };
    lua.push_flag(armed);
    1
}

/// gate.pick_order_status(): the PICK_ORDER row, nil outside the UI's turn.
pub fn pick_order_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let mut n = 0;
    if accept_ui() {
        n = write_status(&mut Row::begin(&mut out));
    }
    push_row(lua, &out, n);
    1
}

/// gate.pick_order_row(index): one PICK_ORDER_ROW; nil past the rows or outside the UI's turn.
pub fn pick_order_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; ROW_BYTES];
    let mut n = 0;
    if accept_ui() && math::isfinite(index) && (0.0..NUMBER_LIMIT).contains(&index) && is_whole(index) {
        let index = float::to_u64_c(index);
        let count = STATE.rows.load(Ordering::SeqCst);
        if let Some(ring) = STATE.ring.get()
            && (index as i64) < count
        {
            n = write_row(&mut Row::begin(&mut out), &ring, index, count);
        }
    }
    push_row(lua, &out, n);
    1
}
