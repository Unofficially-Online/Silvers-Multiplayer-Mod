//! Replay another player's magnet key without starting the local loop sound.
use x4::lua::Lua;
use x4::{Address, Row};

use super::c_api as c;
use super::types::SLOTS;
use super::x4_needs as game;

/// A stock state event, as opposed to an action.
pub const STATE_EVENT: u32 = 1;

/// Both a successful and a failed replay check are cached until the C owner clears the result.
pub fn pins() -> bool {
    let prior = c::pins_state.get();
    if prior != 0 {
        return prior > 0;
    }
    let ok = game::magnet_matches();
    c::pins_state.set(if ok { 1 } else { -1 });
    ok
}

/// The local slot and unmatched events continue through the game's own handler.
pub fn replay(handler: Address, kind: u32, id: i32, value: u32) -> bool {
    if kind != STATE_EVENT || id != game::MAGNET_STATE as i32 || value > 1 || !game::magnet_handler(handler) {
        return false;
    }
    let slot = c::scope_slot().max(1);
    let own = c::capture_slot().max(1);
    if slot == own {
        c::count_own();
        return false;
    }
    let Some(player) = pins().then(game::scoped_player).flatten() else {
        c::count_plain();
        return false;
    };
    game::magnet_set(player, value as u8);
    game::magnet_feedback(value != 0);
    c::count_kept();
    true
}

/// List only players with readable flag and sound fields, in slot order.
pub fn report(row: &mut Row<'_>) {
    if !game::setter_matches() {
        return;
    }
    for slot in 1..=SLOTS {
        if !row.fits() {
            break;
        }
        let player = if slot == 1 { c::host_player() } else { c::guest_player(slot) };
        if let Some((flag, sound)) = game::magnet_status(player) {
            if !row.is_empty() {
                row.append_text(",");
            }
            row.append_uint(slot).append_text("=").append_uint(u32::from(flag));
            row.append_text(".").append_uint(u32::from(sound));
        }
    }
}

/// Only the Lua report adds the local, handled and fallback replay counts.
pub fn magnet(lua: &mut Lua) -> i32 {
    let mut out = [0; 192];
    let mut row = Row::begin(&mut out);
    if c::accept_ui() != 0 {
        report(&mut row);
    }
    if row.end() != 0 {
        row.append_text(" notices=").append_i64(c::own_count());
        row.append_text("/").append_i64(c::kept_count());
        row.append_text("/").append_i64(c::plain_count());
    }
    let n = row.end();
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
