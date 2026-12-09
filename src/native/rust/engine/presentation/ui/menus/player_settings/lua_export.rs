//! The Lua methods gate.player_settings*: the probe arms the module; the UI replay's faction family
//! (native_gate_ui_replay_core.lua) feeds this client's slot faction and reads the rows and themes.
use x4::c::c_char;
use x4::lua::Lua;
use x4::{Row, math};

use super::c_api;
use super::pins_verify::pins;
use super::settings_arm::{arm, arm_why, pins_reason};
use super::state::STATE;
use super::status_write::{state_text, status, themes_of};
use super::types::{HOOKS, ID_MAX, PLAYER_SLOTS};

/// gate.player_settings_pins(): 1, or 0 and the first pinned function that differs.
pub fn player_settings_pins(lua: &mut Lua) -> i32 {
    let ok = c_api::accept_ui() != 0 && pins();
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    let mut why = [0u8; 48];
    let length = pins_reason(c_api::pin_failed_rva(), &mut why);
    lua.push_text(&why[..length]);
    2
}

/// gate.player_settings(): 1 and the number of patched entries, or 0 and why.
pub fn player_settings(lua: &mut Lua) -> i32 {
    let ok = c_api::accept_ui() != 0 && arm();
    lua.push_flag(ok);
    if ok {
        lua.push_number(f64::from(HOOKS));
        return 2;
    }
    lua.push_text(arm_why());
    2
}

/// gate.player_settings_faction(id): this client's slot faction, the owner of its ship; the menus show it as
/// "player".
pub fn player_settings_faction(lua: &mut Lua) -> i32 {
    let id = lua.text(1);
    let mut ok = false;
    if c_api::accept_ui() != 0
        && STATE.armed.get() != 0
        && let Some(id) = id
        && id.len() <= ID_MAX
        && !id.contains(&0)
    {
        STATE.own_id.with_mut(|own| {
            for (to, &from) in own.iter_mut().zip(id) {
                *to = from as c_char;
            }
            own[id.len()] = 0;
        });
        ok = true;
    }
    lua.push_flag(ok);
    1
}

/// A row of `capacity` bytes written by `write`, pushed as text, or nil when off or empty.
fn push_row<const N: usize>(lua: &mut Lua, write: impl FnOnce(&mut Row<'_>)) {
    let mut out = [0u8; N];
    let length = if c_api::accept_ui() != 0 && STATE.armed.get() != 0 {
        let mut row = Row::begin(&mut out);
        write(&mut row);
        row.end() as usize
    } else {
        0
    };
    if length != 0 {
        lua.push_text(&out[..length]);
    } else {
        lua.push_nil();
    }
}

/// gate.player_settings_state(): PLAYER_SETTINGS_STATE, nil when off.
pub fn player_settings_state(lua: &mut Lua) -> i32 {
    push_row::<1536>(lua, state_text);
    1
}

/// gate.player_settings_status(): PLAYER_SETTINGS_STATUS, nil when off.
pub fn player_settings_status(lua: &mut Lua) -> i32 {
    push_row::<768>(lua, status);
    1
}

/// gate.player_settings_themes(slot): slot k's paint and clothing theme IDs, '' for none, nil when off; slot 1
/// answers X4's own player's themes.
pub fn player_settings_themes(lua: &mut Lua) -> i32 {
    let slot = lua.number(1);
    if c_api::accept_ui() == 0
        || STATE.armed.get() == 0
        || !slot.is_finite()
        || math::floor(slot) != slot
        || slot < 1.0
        || slot > PLAYER_SLOTS as f64
    {
        lua.push_nil();
        return 1;
    }
    let (mut paint, mut clothing) = ([0u8; ID_MAX], [0u8; ID_MAX]);
    let (paint_length, clothing_length) =
        themes_of(x4::float::to_u32_c(slot) as usize, &mut paint, &mut clothing);
    lua.push_text(&paint[..paint_length]);
    lua.push_text(&clothing[..clothing_length]);
    2
}
