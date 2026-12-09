//! The pins: X4's functions the module calls or follows, and the three parameter names it posts, still as studied.
use core::ffi::CStr;

use x4::facts::Function;

use super::c_api;
use super::state::STATE;
use super::types::{CATEGORY, LEAVE_NAME, RETURN_NAME};
use x4::data;

/// The pinned functions in C's order (phelm_pin_table): the lookups, the post's chain, the click, the stand-up,
/// the position's type.
static FUNCTIONS: [&Function; 13] = [
    &data::ship::proposed::function::CONTROL_POSITION_OCCUPANT,
    &data::room::proposed::function::CONTROL_POSITION_OCCUPANT,
    &data::ship::proposed::pin::AIPILOT_ENTITY_WHOLE,
    &data::ship::proposed::function::HAS_AIPILOT_AT_WORK,
    &data::ship::proposed::function::HAS_CONTROL_ENTITY_AT_OTHER_POST,
    &data::script_parameters::proposed::function::FIND_VALUE,
    &data::script_value::proposed::function::ALLOCATE_COPY,
    &data::object_signalled_event::function::CONSTRUCT,
    &data::event_source::function::POST_EVENT,
    &data::memory::function::ALLOCATE,
    &data::control_position_action::proposed::function::EXECUTE,
    &data::player::proposed::function::SIGNAL_PILOT_RETURN_TO_CHAIR,
    &data::control_position::proposed::pin::CONNECTION_TYPE,
];

/// The parameter names X4's two posts build, where X4 keeps them and our text (its 0 included), in C's order
/// (phelm_names).
static TEXTS: [(&Function, &CStr); 3] = [
    (&data::script_parameters::proposed::pin::TEXT_NPCSTATEMACHINE, CATEGORY),
    (&data::script_parameters::proposed::pin::TEXT_SIGNAL_LEAVECHAIR, LEAVE_NAME),
    (&data::script_parameters::proposed::pin::TEXT_SIGNAL_PILOTRETURNTOCHAIR, RETURN_NAME),
];

/// Every pin matches; checked once and remembered, the first miss's RVA in pin_failed_rva (phelm_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = true;
        for function in FUNCTIONS {
            if !ok {
                break;
            }
            ok = x4::pin_ok(function);
            if !ok {
                c_api::set_pin_failed_rva(function.rva);
            }
        }
        for (at, text) in TEXTS {
            if !ok {
                break;
            }
            ok = x4::image::text_is(at.rva, text);
            if !ok {
                c_api::set_pin_failed_rva(at.rva);
            }
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
