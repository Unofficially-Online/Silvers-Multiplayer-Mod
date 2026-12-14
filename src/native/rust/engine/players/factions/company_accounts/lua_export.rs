//! The Lua methods gate.company_accounts(1) and gate.company_accounts_status() (UI thread).
use x4::lua::Lua;

use super::accounts_arm::arm;
use super::c_api;
use super::status_write::status;

/// The status method's buffer (`char out[200]`).
const STATUS_BYTES: usize = 200;

/// gate.company_accounts(1): arms the module before the first tick; 1 armed (lua_company_accounts).
pub fn company_accounts(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let ok = on == 1.0 && c_api::accept_ui() != 0 && arm();
    lua.push_flag(ok);
    1
}

/// gate.company_accounts_status(): the row through srow_done, an empty text when none
/// (lua_company_accounts_status).
pub fn company_accounts_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_text(c"company_accounts_status", &mut out, |row| {
        status(row);
        row.end()
    });
    1
}
