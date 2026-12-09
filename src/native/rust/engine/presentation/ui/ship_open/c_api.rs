//! What the C unit sees of the ship open module while C code still reads it (tools/dev/rust_shell.py), and what
//! it asks of C: the tables tests read (ship_open/c_shared.h), the pins (kept C until their facts are pinned),
//! pilot_slots' seats, script_rng's slot swap, the wrapper's C address.
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::*;
use x4::{Address, Row, data};

use super::state::{STATE, VTABLES};
use super::{entries_install, lua_export, opens_filter, status_write};

/// Slots 1..N (pilot_inputs' PILOT_SLOTS).
pub const PLAYER_SLOTS: u32 = 8;

/// The pins: X4's answer, its four callers and their call bytes (sopen_pins).
pub fn pins_hold() -> bool {
    fn_pin_holds() != 0 && (0..4).all(|i| user_pin_holds(i) != 0)
}

/// The status part in a C buffer (status_continue).
fn status(out: *mut c_char, capacity: usize) -> c_int {
    status_write::write_status(&mut Row::continue_c(out, capacity))
}

x4::c_api! {
    module "presentation/ui/ship_open" prefix x4sopen;
    state {
        sopen_on: c_int = STATE.on;
        sopen_installed: c_int = STATE.installed;
        sopen_swapped: [u8; 6] = STATE.swapped;
        sopen_calls: Volatile<i64> = STATE.calls;
        sopen_slot_answers: Volatile<i64> = STATE.slot_answers;
        sopen_original_override: Option<extern "C" fn(Opaque) -> u8> = STATE.original_override;
    }
    functions {
        fn sopen_pins() -> c_int = flag(pins_hold());
        fn sopen_slot_of(ship: *const c_void) -> c_uint = opens_filter::filter_slot(Opaque::of_value(ship as usize));
        fn sopen_wrapper(ship: Opaque) -> u8 = opens_filter::filter_open(ship);
        fn sopen_owned() -> c_int = flag(entries_install::install_owned());
        fn sopen_install() -> c_int = flag(entries_install::install());
        fn sopen_restore() = entries_install::restore();
        fn sopen_intact() -> c_int = flag(entries_install::install_intact());
        fn sopen_status(out: *mut c_char, capacity: usize) -> c_int = status(out, capacity);
    }
    lua {
        lua_ship_sound_open = lua_export::ship_sound_open;
    }
    imports {
        fn accept_ui() -> c_int = "accept_ui()";
        fn fn_pin_holds() -> c_int = "hash_ok(X4P(SOPEN_FN), SOPEN_FN_SIZE, SOPEN_FN_SHA)";
        fn user_pin_holds(i: c_uint) -> c_int = "(hash_ok(X4P(sopen_users[i].rva), sopen_users[i].size, sopen_users[i].sha) && !memcmp(X4P(sopen_calls_at[i]), sopen_call_bytes, 6))";
        fn seated_in(k: c_uint, ship: Opaque) -> c_int = "(pslots[k].seated && (const void *)pslots[k].ship == (const void *)ship)";
        fn vtable_rva(i: c_uint) -> c_uint = "sopen_vtables[i]";
        fn wrapper() -> Address = "(unsigned char *)(void *)sopen_wrapper";
        fn slot_swap(rva: c_uint, expected: Address, value: Address) -> c_int = "script_rng_slot_swap(rva, (void *)expected, (void *)value)";
    }
    constants {
        SOPEN_VTABLES = VTABLES;
        PILOT_SLOTS = PLAYER_SLOTS;
        SOPEN_FN = data::ship::proposed::function::IS_OPEN_TO_PILOT.rva;
        SOPEN_SLOT = data::ship::slot::IS_OPEN_TO_PILOT.offset();
    }
}
