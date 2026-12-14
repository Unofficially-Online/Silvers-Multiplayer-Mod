//! The Lua method gate.pilot_slots_room_attention(on) (UI thread, the probe's config block before the first tick):
//! 1 arms it and checks the pins on the live image; a reloaded UI asking again gets the same answer.
use x4::Row;
use x4::lua::Lua;

use super::c_api;

/// gate.pilot_slots_room_attention(on): 1 or 0, and what refused ("-", "pins:<rva>", "rerun", "value")
/// (lua_pilot_slots_room_attention).
pub fn pilot_slots_room_attention(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let valid = on == 0.0 || on == 1.0;
    // `on` is 0 or 1 wherever it is used as C's (int)on below
    let on_int = i32::from(on == 1.0);
    let mut pins = [0u8; 32];
    let mut why: &[u8] = b"-";
    let mut ok = valid && (c_api::issued_tick() == 0 || c_api::on() == on_int);
    if !ok {
        why = if valid { b"rerun" } else { b"value" };
    } else if on == 1.0 {
        let (armed, failed_rva) = c_api::arm_check();
        if !armed {
            let mut row = Row::begin(&mut pins);
            row.append_text("pins:").append_hex(failed_rva);
            let length = row.finish();
            why = &pins[..length.min(pins.len() - 1)];
            ok = false;
        }
    }
    if ok {
        c_api::set_on(on_int);
    }
    lua.push_flag(ok);
    lua.push_text(why);
    2
}
