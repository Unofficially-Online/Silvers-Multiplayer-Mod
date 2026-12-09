//! The Lua methods: gate.order_canon(mode[, from, to]), gate.order_canon_status(), gate.order_canon_row(index),
//! gate.address_order(tick), gate.address_order_status(), gate.address_order_row(index).
use core::sync::atomic::Ordering;

use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api::{accept_ui, arm};
use super::census_arm::{arm as arm_census, arm_tick_sample};
use super::state::STATE;
use super::types::{CENSUS_RING, CENSUS_TICK_LIMIT, Mode};
use super::window_set::set_window;
use super::{census_write, rows_write};

/// Highest index or tick a Lua number names exactly (2^53).
const NUMBER_LIMIT: f64 = 9_007_199_254_740_992.0;
/// Bytes of the ORDER_CANON status row's buffer (C's `char out[384]`).
const STATUS_BYTES: usize = 384;
/// Bytes of the ADDRESS_ORDER status row's buffer (C's `char out[256]`).
const CENSUS_STATUS_BYTES: usize = 256;
/// Bytes of a row's buffer (C's `char out[512]`).
const ROW_BYTES: usize = 512;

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

/// A Lua index is a whole number in 0..2^53.
fn is_index(index: f64) -> bool {
    math::isfinite(index) && (0.0..NUMBER_LIMIT).contains(&index) && is_whole(index)
}

/// The first `n` bytes of `out` pushed as text, nil for 0.
fn push_row(lua: &mut Lua, out: &[u8], n: i32) {
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
}

/// gate.order_canon(mode[, from, to]): the row window (when both are finite and `to` > 0) and the arming, before the
/// snapshot load; 1 when armed.
pub fn order_canon(lua: &mut Lua) -> i32 {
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

/// gate.order_canon_status(): the ORDER_CANON row, nil outside the UI's turn.
pub fn order_canon_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let mut n = 0;
    if accept_ui() {
        n = rows_write::write_status(&mut Row::begin(&mut out));
    }
    push_row(lua, &out, n);
    1
}

/// gate.order_canon_row(index): one ORDER_CANON_ROW; nil past the rows or outside the UI's turn.
pub fn order_canon_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; ROW_BYTES];
    let mut n = 0;
    if accept_ui() && is_index(index) {
        let index = float::to_u64_c(index);
        let count = STATE.rows.load(Ordering::SeqCst);
        if let Some(ring) = STATE.ring.get()
            && (index as i64) < count
        {
            n = rows_write::write_row(&mut Row::begin(&mut out), &ring, index, count);
        }
    }
    push_row(lua, &out, n);
    1
}

/// gate.address_order(tick): the census of the macro and ware orders armed (now and at `tick`); 1 when armed.
pub fn address_order(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let ok = math::isfinite(tick) && tick >= 1.0 && tick <= CENSUS_TICK_LIMIT as f64 && is_whole(tick);
    lua.push_flag(ok && arm_census(float::to_u64_c(tick)));
    1
}

/// gate.address_order_status(): the ADDRESS_ORDER row, nil outside the UI's turn.
pub fn address_order_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; CENSUS_STATUS_BYTES];
    let mut n = 0;
    if accept_ui() {
        n = census_write::write_status(&mut Row::begin(&mut out));
    }
    push_row(lua, &out, n);
    1
}

/// gate.address_order_row(index): the second sample when due, then one census row; nil past the rows or outside the
/// UI's turn.
pub fn address_order_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; ROW_BYTES];
    let mut n = 0;
    if accept_ui() {
        arm_tick_sample();
    }
    if accept_ui() && is_index(index) {
        let index = float::to_u64_c(index);
        let count = STATE.census_rows.load(Ordering::SeqCst);
        if let Some(ring) = STATE.census_ring.get()
            && (index as i64) < count
            && index < CENSUS_RING as u64
        {
            n = census_write::write_row(&mut Row::begin(&mut out), &ring.rows()[index as usize], index);
        }
    }
    push_row(lua, &out, n);
    1
}
