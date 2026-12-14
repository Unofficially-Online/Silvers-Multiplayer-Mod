//! The gate.ui_inventory_* functions the probe and the family's Lua half call: arming, a click's recording
//! scope, a slot's player entity, the status row.
use x4::lua::Lua;
use x4::{Row, data, float, math};

use super::c_api::{self, PLAYER_SLOTS};
use super::digits_write::write_u64;
use super::state::STATE;
use super::types::RECORD_MAX;
use super::{inventory_arm, scopes_set, status_write};

/// The status row's buffer in gate.ui_inventory_status (C's `char text[160]`).
const STATUS_BYTES: usize = 160;

/// gate.ui_inventory(): 1, or 0 and the reason. After gate.ui_replay and gate.ui_guard, before step 1.
pub fn ui_inventory(lua: &mut Lua) -> i32 {
    let ok = c_api::accept_ui() != 0 && inventory_arm::arm();
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    lua.push_text(STATE.why.get().bytes().expect("uiinv_why"));
    2
}

/// gate.ui_inventory_scope(1): opens it (1, or 0 when the family cannot capture now).
/// gate.ui_inventory_scope(0): closes it: the recorded rows, or nil and 'lost' (the click is refused).
pub fn ui_inventory_scope(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    if c_api::accept_ui() == 0 {
        lua.push_nil();
        return 1;
    }
    if on == 1.0 {
        lua.push_flag(scopes_set::begin());
        return 1;
    }
    if scopes_set::end() != 0 {
        lua.push_nil();
        lua.push_text(b"lost");
        return 2;
    }
    let record = STATE.record.load();
    let mut rows = [0u8; RECORD_MAX];
    let mut length = 0;
    while length < RECORD_MAX && record[length] != 0 {
        rows[length] = record[length] as u8;
        length += 1;
    }
    lua.push_text(&rows[..length]);
    1
}

/// gate.ui_inventory_player(slot): the runtime ID (decimal) of the slot's own player entity, nil when it has
/// none now (read only; client k's menus see slot 1's entity as "the player": the Lua half reads slot k's).
pub fn ui_inventory_player(lua: &mut Lua) -> i32 {
    let slot = lua.number(1);
    let player = if c_api::accept_ui() != 0
        && math::isfinite(slot)
        && math::floor(slot) == slot
        && slot >= 1.0
        && slot <= f64::from(PLAYER_SLOTS)
    {
        c_api::slot_player(float::to_u32_c(slot))
    } else {
        x4::Address::NULL
    };
    let id =
        if player.is_null() { None } else { player.offset(data::component::RUNTIME_ID.offset).read::<u64>() };
    match id {
        Some(id) if id != 0 => {
            let mut digits = [0u8; 20];
            let start = write_u64(id, &mut digits);
            lua.push_text(&digits[start..]);
        }
        _ => lua.push_nil(),
    }
    1
}

/// Report the last supported click kind before Lua sends the recorded section.
pub fn ui_inventory_kinds(lua: &mut Lua) -> i32 {
    let kinds = if c_api::accept_ui() != 0 { c_api::inventory_kinds() } else { 0 };
    lua.push_number(f64::from(kinds));
    1
}

/// gate.ui_inventory_status(): the status row, nil when it does not fit or the call is not the UI's.
pub fn ui_inventory_status(lua: &mut Lua) -> i32 {
    let mut text = [0u8; STATUS_BYTES];
    let n = {
        let mut row = Row::begin(&mut text);
        status_write::status(&mut row);
        row.length()
    };
    if c_api::accept_ui() == 0 || n <= 0 || n as usize >= STATUS_BYTES {
        lua.push_nil();
        return 1;
    }
    lua.push_text(&text[..n as usize]);
    1
}
