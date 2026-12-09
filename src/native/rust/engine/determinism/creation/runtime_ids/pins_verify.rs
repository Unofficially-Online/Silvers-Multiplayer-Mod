//! The pins: the map's functions (the arm), every site table call and routed body (the local lists), SetAttention
//! (the UI element rule), the cue and AI paths (names, checked once).
use x4::data::{
    ai_script_context, component, id_base, id_registry, md_cue, script_event_handler, universe_id_map,
};
use x4::{Address, pin_ok};

use super::sites::BODIES;
use super::state::STATE;

/// The opcode of `call rel32` (an x86 instruction byte).
const CALL_OPCODE: u8 = 0xe8;
/// The bytes of `call rel32`.
const CALL_BYTES: usize = 5;
/// The bytes of its rel32.
const REL_BYTES: usize = 4;

/// The map's own functions are 9.00's (C's rid_pins).
pub fn pins() -> bool {
    pin_ok(&id_base::proposed::pin::ASSIGN_NEW_ID_104)
        && pin_ok(&id_registry::proposed::pin::INSERT_AT_SLOT)
        && pin_ok(&id_registry::proposed::function::ENSURE_FREE_SLOTS)
        && pin_ok(&universe_id_map::function::FIND)
}

/// The address `bytes` before a 9.00 RVA's address.
fn before(rva: u32, bytes: usize) -> Address {
    Address::new(x4::image::address(rva).value() - bytes)
}

/// Every call of the site table calls its function and every routed body is 9.00's (C's rid_local_pins).
pub fn local_pins() -> bool {
    for site in STATE.sites.load() {
        if site.target == 0 {
            continue;
        }
        // rel32 byte by byte (C's memcpy): the field is unaligned.
        let at = before(site.lo, REL_BYTES);
        let rel = i32::from_le_bytes([0, 1, 2, 3].map(|byte| at.offset(byte).load_plain::<u8>()));
        if x4::image::address(site.lo - CALL_BYTES as u32).load_plain::<u8>() != CALL_OPCODE
            || x4::image::rel(site.lo, rel) != site.target
        {
            return false;
        }
    }
    BODIES.iter().all(|&body| pin_ok(body))
}

/// SetAttention's prologue up to the slot-703 call and its body through the handler call (C's
/// rid_ui_element_pins).
pub fn ui_element_pins() -> bool {
    pin_ok(&component::proposed::pin::SET_ATTENTION_3D5660)
        && pin_ok(&component::proposed::pin::SET_ATTENTION_BODY)
}

/// The cue path: Cue_CreateInstance keeps the static cue in rdi up to the constructor's call (C's rid_cue_pins).
pub fn cue_pins() -> bool {
    if STATE.cue_pins_checked.get() == 0 {
        let good = pin_ok(&md_cue::proposed::pin::CREATE_INSTANCE)
            && x4::image::address(script_event_handler::proposed::ASSIGN_CALL).load_plain::<u8>()
                == CALL_OPCODE;
        STATE.cue_pins_checked.set(if good { 1 } else { -1 });
    }
    STATE.cue_pins_checked.get() == 1
}

/// The AI path: AIScriptContext's constructor keeps the AI script in rsi up to the call (C's rid_ai_pins).
pub fn ai_pins() -> bool {
    if STATE.ai_pins_checked.get() == 0 {
        let good = pin_ok(&ai_script_context::proposed::function::CONSTRUCT_6A)
            && x4::image::address(script_event_handler::proposed::ASSIGN_CALL).load_plain::<u8>()
                == CALL_OPCODE;
        STATE.ai_pins_checked.set(if good { 1 } else { -1 });
    }
    STATE.ai_pins_checked.get() == 1
}
