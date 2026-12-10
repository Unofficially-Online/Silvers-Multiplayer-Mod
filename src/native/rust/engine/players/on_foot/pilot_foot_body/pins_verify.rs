//! The pins: X4's functions the bodies call or rely on, the seat's call of connect_by_filter with the player
//! slot's filter, and the kill guard's site; checked once.
use x4::data::{component, connection_filter, player};
use x4::facts::Function;

use super::c_api;
use super::state::STATE;

/// The pinned functions in C's order (pfbody_pin_table): connect, the kill, off the parent, the parent change,
/// the Player's parent change and camera maker, the "in the universe" setter.
static FUNCTIONS: [&Function; 7] = [
    &component::proposed::pin::CONNECT_BY_FILTER_WHOLE,
    &component::proposed::pin::KILL_RECURSIVE_WHOLE,
    &component::proposed::function::DISCONNECT,
    &component::proposed::function::CHANGE_PARENT,
    &player::proposed::function::CHANGE_PARENT,
    &player::proposed::function::MAKE_CAMERA,
    &component::proposed::pin::SET_IN_UNIVERSE_WHOLE,
];

/// x86 `lea rdx, [rip + rel32]`: where its displacement starts and its length (an encoding, not an X4 fact).
const LEA_DISPLACEMENT_AT: u32 = 3;
/// x86 `lea rdx, [rip + rel32]`: its length in bytes.
const LEA_LENGTH: u32 = 7;

/// x86 `call rel32`: its opcode (an encoding, not an X4 fact).
const CALL_REL32: u8 = 0xe8;
/// x86 `call rel32`: where its displacement starts.
const CALL_DISPLACEMENT_AT: u32 = 1;

/// A plain byte of the image at `rva` (C's `X4P(rva)[0]`).
fn image_byte(rva: u32) -> u8 {
    x4::image::address(rva).load_plain::<u8>()
}

/// The target of a rel32 field at `rva` whose instruction ends at `end` (C's X4REL(end, *(int32_t *)X4P(rva))).
fn image_rel(end: u32, rva: u32) -> u32 {
    x4::image::rel(end, x4::image::address(rva).load_plain::<i32>())
}

/// enter_control_position loads the player slot's filter into rdx and calls connect_by_filter (the seat).
fn seat_calls_connect() -> bool {
    let load = &player::proposed::site::ENTER_CONTROL_POSITION_LOAD_PLAYER_SLOT_FILTER;
    let call = &player::proposed::site::ENTER_CONTROL_POSITION_CALL_CONNECT_BY_FILTER;
    let call_end = player::proposed::rva::ENTER_CONTROL_POSITION_CALL_CONNECT_BY_FILTER_RETURN;
    let opcode = load.original();
    image_byte(load.rva) == opcode[0]
        && image_byte(load.rva + 1) == opcode[1]
        && image_byte(load.rva + 2) == opcode[2]
        && image_rel(load.rva + LEA_LENGTH, load.rva + LEA_DISPLACEMENT_AT)
            == connection_filter::global::PLAYER_SLOT.rva
        && image_byte(call.rva) == CALL_REL32
        && image_rel(call_end, call.rva + CALL_DISPLACEMENT_AT)
            == component::proposed::function::CONNECT_BY_FILTER.rva
}

/// KillRecursive's first call still X4's bytes, its 5 patched bytes inside one 16-byte block.
fn kill_site_holds() -> bool {
    let site = component::proposed::site::KILL_RECURSIVE_CALL_SPARE_ON_KILL.rva;
    let bytes = x4::image::address(site).load_plain::<u64>().to_le_bytes();
    bytes == STATE.kill_bytes.get() && (site + 4) & !15 == site & !15
}

/// Every pin matches; checked once and remembered, the first miss's RVA in pin_failed_rva (pfbody_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = true;
        for function in FUNCTIONS {
            if !ok {
                break;
            }
            ok = c_api::pin_holds(function);
            if !ok {
                c_api::set_pin_failed_rva(function.rva);
            }
        }
        if ok {
            ok = seat_calls_connect();
            if !ok {
                c_api::set_pin_failed_rva(
                    player::proposed::site::ENTER_CONTROL_POSITION_LOAD_PLAYER_SLOT_FILTER.rva,
                );
            }
        }
        if ok {
            ok = kill_site_holds();
            if !ok {
                c_api::set_pin_failed_rva(component::proposed::site::KILL_RECURSIVE_CALL_SPARE_ON_KILL.rva);
            }
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
