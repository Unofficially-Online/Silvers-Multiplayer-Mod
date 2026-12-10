//! What the C unit sees of mode tint while C code still reads it (tools/dev/rust_shell.py), and the module's two
//! calls into X4.
use core::ptr;

use x4::c::*;
use x4::{Address, CText};

use super::state::STATE;
use super::types::MODES;
use super::{lua_export, pins_verify, status_write, tint_apply};
use x4::data;

/// Slots 1..N (pilot_inputs' PILOT_SLOTS); players 2..N are the module's.
pub const SLOTS: u32 = 8;

/// Windows' access violation: what C's call through a NULL vtable entry raises.
const EXCEPTION_ACCESS_VIOLATION: u32 = 0xc000_0005;

/// The access violation's first parameter for an execute fault.
const EXECUTE_FAULT: usize = 8;

/// C's `image != NULL`: the gate has verified and mapped X4 (or a C test put its stand-in there).
pub fn image_mapped() -> bool {
    !x4::image::base().is_null()
}

/// X4's colour-blind transform of `argb` in place through the colour map `map` (colour_map.apply_colour_blind).
pub fn colour_blind_apply(map: Address, argb: &mut u32) {
    let apply: extern "C" fn(*mut void, *mut u32) =
        data::colour_map::proposed::function::APPLY_COLOUR_BLIND.as_c_fn();
    apply(map.as_c().cast(), ptr::from_mut(argb));
}

/// X4's reset_hud_colors (UI controller slot 105) on `controller`; vtable and entry loaded plain, as C's call does.
pub fn hud_colours_reset(controller: Address) {
    let reset = x4::call::vtable_entry_of_live::<Option<extern "C" fn(*mut void)>>(
        controller.as_c().cast(),
        data::ui_controller::proposed::slot::RESET_HUD_COLORS,
    );
    match reset {
        Some(reset) => reset(controller.as_c().cast()),
        // C calls through a NULL entry: the same access violation, raised (declared deviation: its address).
        None => x4::guard::raise_with(EXCEPTION_ACCESS_VIOLATION, 0, &[EXECUTE_FAULT, 0]),
    }
}

x4::c_api! {
    module "presentation/ui/mode_tint" prefix x4mtint;
    state {
        mtint_checked: c_int = STATE.pins_checked;
        mtint_ok: c_int = STATE.pins_ok;
        mtint_last: c_int = STATE.last_activity;
        mtint_sets: Volatile<i64> = STATE.sets;
        mtint_resets: Volatile<i64> = STATE.resets;
        mtint_refused: Volatile<i64> = STATE.refused;
        mtint_why: CText = STATE.why;
        mtint_own_slot_test: Option<extern "C" fn() -> c_int> = STATE.own_slot_test;
    }
    functions {
        fn mtint_apply(activity: c_int) -> c_int = flag(tint_apply::apply(activity));
        fn mtint_pins() -> c_int = flag(pins_verify::pins());
        fn mtint_look(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::look);
    }
    lua {
        lua_mode_tint = lua_export::mode_tint;
        lua_mode_tint_look = lua_export::mode_tint_look;
    }
    imports {
        fn own_slot() -> u32 = "stats.slot";
    }
    constants {
        PILOT_SLOTS = SLOTS;
        MTINT_MODES = MODES;
        MTINT_ACTION = data::set_cockpit_tint_action::function::EXECUTE.rva;
        MTINT_ACTION_SIZE = data::set_cockpit_tint_action::function::EXECUTE.size;
        MTINT_TRANSFORM = data::colour_map::proposed::pin::APPLY_COLOUR_BLIND_WHOLE.rva;
        MTINT_TRANSFORM_SIZE = data::colour_map::proposed::pin::APPLY_COLOUR_BLIND_WHOLE.size;
        MTINT_COLOUR = data::cockpit_tint::global::COLOUR.rva;
        MTINT_FREQUENCY = data::cockpit_tint::global::FREQUENCY.rva;
        MTINT_END_FREQUENCY = data::cockpit_tint::global::END_FREQUENCY.rva;
        MTINT_AMPLITUDE = data::cockpit_tint::global::AMPLITUDE.rva;
        MTINT_DURATION = data::cockpit_tint::global::DURATION.rva;
        MTINT_UI = data::game_client::global::INSTANCE.rva;
        MTINT_UI_HUD = data::game_client::UI_CONTROLLER_CELL;
        MTINT_HUD_SET = data::ui_controller::proposed::slot::UPDATE_HUD_COLORS.offset();
        MTINT_HUD_RESET = data::ui_controller::proposed::slot::RESET_HUD_COLORS.offset();
        MTINT_COLOURS = data::colour_map::global::INSTANCE.rva;
    }
}
