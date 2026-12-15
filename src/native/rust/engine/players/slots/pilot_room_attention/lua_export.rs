//! The Lua method gate.pilot_slots_room_attention(on, first) (UI thread, the probe's config block before the first tick):
//! 1 arms it and checks the pins on the live image; a reloaded UI asking again gets the same answer.
use x4::Row;
use x4::lua::Lua;

use super::c_api;

/// Arm the seated player pass once. A UI reload must repeat the original choice.
pub fn pilot_slots_player_attention(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let value = i32::from(on == 1.0);
    let switch = &super::state::STATE.player_on;
    let ok = (on == 0.0 || on == 1.0) && (c_api::issued_tick() == 0 || switch.get() == value);
    if ok {
        switch.set(value);
    }
    lua.push_flag(ok);
    1
}

/// gate.pilot_slots_room_attention(on, first): 1 or 0, and what refused ("-", "pins:<rva>", "rerun", "value")
/// (lua_pilot_slots_room_attention).
pub fn pilot_slots_room_attention(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let first = lua.number(2);
    let valid = valid_options(on, first);
    let first_int = i32::from(first == 1.0);
    // `on` is 0 or 1 wherever it is used as C's (int)on below
    let on_int = i32::from(on == 1.0);
    let mut pins = [0u8; 32];
    let mut why: &[u8] = b"-";
    let same = || c_api::on() == on_int && c_api::first() == first_int;
    let mut ok = valid && (c_api::issued_tick() == 0 || same());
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
        c_api::set_first(first_int);
    }
    lua.push_flag(ok);
    lua.push_text(why);
    2
}

/// Player one needs the same room hooks as every other player.
fn valid_options(on: f64, first: f64) -> bool {
    (on == 0.0 || on == 1.0) && (first == 0.0 || (first == 1.0 && on == 1.0))
}

#[cfg(test)]
/// Switch combinations, including absent and invalid values.
mod tests {
    use super::valid_options;

    /// Reject invalid switches and a request for player one alone.
    #[test]
    fn first_player_requires_room_attention() {
        assert!(valid_options(1.0, 0.0));
        assert!(valid_options(1.0, 1.0));
        assert!(valid_options(0.0, 0.0));
        assert!(!valid_options(0.0, 1.0));
        assert!(!valid_options(1.0, 2.0));
        assert!(!valid_options(f64::NAN, 0.0));
    }
}
