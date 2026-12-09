//! The Lua methods: gate.nav_cadence(mode), gate.nav_cadence_watch(saved), gate.nav_probe_init(),
//! gate.nav_params_init(), gate.nav_cadence_row(index), gate.nav_cadence_status().
use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api;
use super::rows_write::{read_count, write_row, write_status};
use super::states_log::set_watched;
use super::switches_arm::{arm, arm_params, arm_probe};
use super::types::mode;

/// Highest row index a Lua number can name exactly (2^53).
const INDEX_LIMIT: f64 = 9_007_199_254_740_992.0;
/// Bytes of a state row's text (C's `char out[256]`).
const ROW_BYTES: usize = 256;
/// Bytes of the status row's text (C's `char out[6144]`).
const STATUS_BYTES: usize = 6144;
/// Hex digits of a saved ID.
const ID_DIGITS: usize = 16;

/// gate.nav_cadence(mode): 'far', 'every' or 'observe', before the first frame; 1 armed.
pub fn nav_cadence(lua: &mut Lua) -> i32 {
    let requested = match lua.text(1) {
        Some(b"far") => mode::FAR,
        Some(b"every") => mode::EVERY,
        Some(b"observe") => mode::OBSERVE,
        _ => mode::OFF,
    };
    let armed = requested != mode::OFF && arm(requested);
    lua.push_number(if armed { 1.0 } else { 0.0 });
    1
}

/// gate.nav_cadence_row(index): the NAV_CADENCE_ROW of that index, or nil.
pub fn nav_cadence_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; ROW_BYTES];
    let mut length = 0;
    if c_api::accept_ui()
        && math::isfinite(index)
        && (0.0..INDEX_LIMIT).contains(&index)
        && float::floor(index) == index
    {
        let index = float::to_u64_c(index);
        let mut row = Row::begin(&mut out);
        let count = read_count();
        if (index as i64) < count {
            length = write_row(&mut row, index, count);
        }
    }
    if length != 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// A saved ID as 16 lowercase hex digits; None otherwise.
fn parse_id(text: Option<&[u8]>) -> Option<u64> {
    let text = text?;
    if text.len() != ID_DIGITS {
        return None;
    }
    let mut value = 0u64;
    for &c in text {
        let digit = match c {
            b'0'..=b'9' => c - b'0',
            b'a'..=b'f' => c - b'a' + 10,
            _ => return None,
        };
        value = (value << 4) | u64::from(digit);
    }
    Some(value)
}

/// gate.nav_cadence_watch(saved): one more watched ship, its saved ID as 16 lowercase hex digits; 1 added.
pub fn nav_cadence_watch(lua: &mut Lua) -> i32 {
    let added = parse_id(lua.text(1)).is_some_and(set_watched);
    lua.push_number(if added { 1.0 } else { 0.0 });
    1
}

/// gate.nav_probe_init(): the obstacle-probe deadlines a save loaded with are due now; after nav_cadence.
pub fn nav_probe_init(lua: &mut Lua) -> i32 {
    lua.push_number(if arm_probe() { 1.0 } else { 0.0 });
    1
}

/// gate.nav_params_init(): the parameter refresh deadlines a save loaded with are due now; after it.
pub fn nav_params_init(lua: &mut Lua) -> i32 {
    lua.push_number(if arm_params() { 1.0 } else { 0.0 });
    1
}

/// gate.nav_cadence_status(): the NAV_CADENCE row, or nil.
pub fn nav_cadence_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"nav_cadence_status", &mut out, |row| {
        if c_api::accept_ui() { write_status(row) } else { 0 }
    });
    1
}
