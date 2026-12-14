//! The module's Lua methods (gate.*): the session's switches, the frame's latch, the rows and the status row.
use x4::lua::Lua;

use super::c_api;
use super::types::*;
use super::{changes_log, objects_filter, patches_install, phantoms_arm, status_write, viewpoints_latch};

/// The largest whole number a Lua number holds exactly (2^53).
const LUA_WHOLE_LIMIT: f64 = 9_007_199_254_740_992.0;

/// A Lua number that is a whole number in 0..2^53 (from `low` on).
fn whole(value: f64, low: f64) -> bool {
    value.is_finite() && value >= low && value < LUA_WHOLE_LIMIT && x4::math::floor(value) == value
}

/// A filter's mode by its name: 'block' or 'observe' (anything else: off).
fn filter_mode_named(name: Option<&[u8]>) -> FilterMode {
    match name {
        Some(b"block") => FilterMode::BLOCK,
        Some(b"observe") => FilterMode::OBSERVE,
        _ => FilterMode::OFF,
    }
}

/// gate.view_points('players'|'observe'): arms the module (1 = armed).
pub fn view_points(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"players") => Mode::PLAYERS,
        Some(b"observe") => Mode::OBSERVE,
        _ => Mode::OFF,
    };
    let armed = mode != Mode::OFF && patches_install::module_arm(mode);
    lua.push_flag(armed);
    1
}

/// gate.view_points_frame(tick): the latch of an admitted step.
pub fn view_points_frame(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let latched = whole(tick, 1.0) && viewpoints_latch::frame_latch(x4::float::to_u64_c(tick));
    lua.push_flag(latched);
    1
}

/// gate.view_points_rows(): turns the diagnostic rows on.
pub fn view_points_rows(lua: &mut Lua) -> i32 {
    let armed = changes_log::rows_arm();
    lua.push_flag(armed);
    1
}

/// gate.view_points_triggers('block'|'observe'): the camera and cutscene trigger filter.
pub fn view_points_triggers(lua: &mut Lua) -> i32 {
    let mode = filter_mode_named(lua.text(1));
    let armed = mode != FilterMode::OFF && objects_filter::triggers_arm(mode);
    lua.push_flag(armed);
    1
}

/// gate.view_points_ui('block'|'observe'): the client-local scope filter.
pub fn view_points_ui(lua: &mut Lua) -> i32 {
    let mode = filter_mode_named(lua.text(1));
    let armed = mode != FilterMode::OFF && objects_filter::ui_arm(mode);
    lua.push_flag(armed);
    1
}

/// gate.view_points_source('player'|'ship'): where the view point comes from without pilot slots.
pub fn view_points_source(lua: &mut Lua) -> i32 {
    // C copies at most 7 bytes and compares as a C string: the name ends at its first 0.
    let armed = match lua.text(1) {
        Some(name) if !name.is_empty() && name.len() < 8 => {
            let end = name.iter().position(|&byte| byte == 0).unwrap_or(name.len());
            viewpoints_latch::source_arm(Some(&name[..end]))
        }
        _ => false,
    };
    lua.push_flag(armed);
    1
}

/// gate.view_points_mask(0..255): the pilot slots that count (bit k-1 = slot k).
pub fn view_points_mask(lua: &mut Lua) -> i32 {
    let armed = viewpoints_latch::mask_arm(lua.number(1));
    lua.push_flag(armed);
    1
}

/// gate.view_present(0|1|2): a slot nobody is at is no view point (off, 'left', 'all').
pub fn view_present(lua: &mut Lua) -> i32 {
    let armed = viewpoints_latch::present_arm(lua.number(1));
    lua.push_flag(armed);
    1
}

/// gate.view_phantoms(hop, stagger): phantom players (then one gate.view_phantom_route per player).
pub fn view_phantoms(lua: &mut Lua) -> i32 {
    let armed = c_api::accept_ui() != 0 && phantoms_arm::phantoms_arm(lua.number(1), lua.number(2));
    lua.push_flag(armed);
    1
}

/// The saved IDs of "id,id,.." (1..16 lower-case hex digits each, at most the stops of a route); None when malformed.
fn route_read(text: &[u8], ids: &mut [u64; ROUTE_STOPS_MAX]) -> Option<usize> {
    let mut count = 0;
    let mut digits = 0;
    let mut value = 0u64;
    for at in 0..=text.len() {
        let byte = if at < text.len() { text[at] } else { b',' };
        if byte == b',' {
            if digits == 0 || count >= ROUTE_STOPS_MAX {
                return None;
            }
            ids[count] = value;
            count += 1;
            value = 0;
            digits = 0;
            continue;
        }
        let digit = match byte {
            b'0'..=b'9' => byte - b'0',
            b'a'..=b'f' => byte - b'a' + 10,
            _ => return None,
        };
        digits += 1;
        if digits > 16 {
            return None;
        }
        value = (value << 4) | u64::from(digit);
    }
    Some(count)
}

/// gate.view_phantom_route("id,id,.."): one phantom player's route of saved IDs.
pub fn view_phantom_route(lua: &mut Lua) -> i32 {
    let mut ids = [0u64; ROUTE_STOPS_MAX];
    let text = lua.text(1);
    let accepted = c_api::accept_ui() != 0;
    let stops = match text {
        Some(text) if accepted && !text.is_empty() => route_read(text, &mut ids),
        _ => None,
    };
    let taken = stops.is_some_and(|stops| phantoms_arm::route_arm(&ids[..stops]));
    lua.push_flag(taken);
    1
}

/// gate.view_points_row(index): diagnostic row `index` as text, or nil.
pub fn view_points_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 512];
    let mut length = 0;
    if c_api::accept_ui() != 0 && whole(index, 0.0) {
        let mut row = x4::Row::begin(&mut out);
        if changes_log::row_text_write(x4::float::to_u64_c(index), &mut row) {
            length = row.end();
        }
    }
    if length > 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.view_points_status(): the VIEW_POINTS status row, or nil.
pub fn view_points_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 2048];
    lua.push_status_row(c"view_points_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        status_write::status_write(row);
        row.end()
    });
    1
}

/// gate.view_points_max(): how many view points the gate keeps (the probe's checks use it).
pub fn view_points_max(lua: &mut Lua) -> i32 {
    lua.push_number(POINTS_MAX as f64);
    1
}
