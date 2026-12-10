//! The pins: X4's first-person handlers, the context callback, the registrations, GetUp, the frame update's
//! first-person paths, the context refresh, the double-tap clock and the look step's mouse branch; checked once.
use x4::data::{first_person_controller, game_client, player, timer, universe};
use x4::facts::Function;

use super::c_api;
use super::state::STATE;

/// The pinned functions in C's order (pfoot_pin_table).
static FUNCTIONS: [&Function; 12] = [
    &first_person_controller::proposed::function::INPUT_STATE,
    &first_person_controller::proposed::pin::INPUT_RANGE,
    &first_person_controller::proposed::pin::INPUT_ACTION,
    &first_person_controller::proposed::function::INPUT_CONTEXT_CHANGED,
    &game_client::proposed::function::INIT_INPUT,
    &player::proposed::pin::GET_UP,
    &universe::proposed::pin::FRAME_UPDATE_FPC_CALL,
    &universe::proposed::pin::FRAME_UPDATE_PLAYER_CONTROLLER_SKIP,
    &player::proposed::function::IN_COCKPIT,
    &first_person_controller::proposed::pin::WITHDRAW_INPUT_CONTEXTS,
    &timer::proposed::function::GET_REAL_TIME,
    &first_person_controller::proposed::pin::LOOK_STEP_MOUSE_BRANCH,
];

/// Every pin matches; checked once and remembered, the first miss's RVA in pin_failed_rva (pfoot_pins).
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
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
