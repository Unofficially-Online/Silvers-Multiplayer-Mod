//! Field order and array indices are the probe's wire interface.
use x4::lua::Lua;

use super::c_api;

/// Publish the inputs in slot order, reading each row after the preceding Lua calls.
fn push_list(lua: &mut Lua) {
    lua.new_table(c_api::clients() as i32, 0);
    let mut i = 0;
    while i < c_api::clients() {
        let value = if c_api::version() == 3 { c_api::blob(i) } else { c_api::command(i) };
        lua.push_text(value.bytes().expect("push_inputs: value"));
        lua.set_index(-2, i as i32 + 1);
        i += 1;
    }
    lua.set_field(-2, c"inputs");
}

/// Add the applicable window fields, omitting a fixed window's source tick until it exists.
fn push_window(lua: &mut Lua) {
    if c_api::adaptive() != 0 {
        c_api::push_adaptive(lua.state());
        return;
    }
    if c_api::window() == 0 {
        return;
    }
    lua.push_number(f64::from(c_api::window()));
    lua.set_field(-2, c"lookahead");
    if c_api::issued() > u64::from(c_api::window()) {
        let tick = c_api::issued().wrapping_sub(1).wrapping_sub(u64::from(c_api::window()));
        lua.push_number(tick as f64);
        lua.set_field(-2, c"inputs_tick");
    }
}

/// Add the poll fields, including both fixed commands even on a runtime without rawseti.
pub fn push(lua: &mut Lua) {
    lua.push_number(f64::from(c_api::version()));
    lua.set_field(-2, c"wire_version");
    lua.push_number(f64::from(c_api::clients()));
    lua.set_field(-2, c"clients");
    if c_api::version() == 2 {
        c_api::push_command(lua, 0);
        lua.set_field(-2, c"input1");
        c_api::push_command(lua, 1);
        lua.set_field(-2, c"input2");
    }
    if Lua::has_set_index() {
        push_list(lua);
        push_window(lua);
    }
}
