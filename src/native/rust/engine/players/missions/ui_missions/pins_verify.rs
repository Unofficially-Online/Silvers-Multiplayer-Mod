//! The 9.00 code that gives the module's offsets and events their meaning, pinned once at the arming.
use x4::data::{conversation_manager, game_client, mission, mission_manager};
use x4::facts::Function;
use x4::require::pin_ok;

use super::c_api;
use super::state::STATE;

/// The pins in C's order (uimis_pin_table): the five exports, StartConversationFromMenu's idle test, the
/// conversation state writer, the mission manager's creation, GameClient::Init's store of the conversation manager.
static PINS: [&Function; 9] = [
    &mission::proposed::pin::ABORT,
    &mission::proposed::function::SET_ACTIVE,
    &mission::proposed::pin::BRIEFING_INTERACT_BUTTON_CLICKED,
    &mission::proposed::function::START_BRIEFING,
    &mission::proposed::function::STOP_BRIEFING,
    &conversation_manager::proposed::pin::START_FROM_MENU_IDLE_TEST,
    &conversation_manager::proposed::function::STATE_WRITER,
    &mission_manager::proposed::function::CREATE,
    &game_client::proposed::pin::INIT_STORES_CONVERSATION_MANAGER,
];

/// True when every pin holds; the first that fails goes to pin_failed_rva. Checked once (uimis_pins).
pub fn verify_pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = true;
        for pin in PINS {
            ok = pin_ok(pin);
            if !ok {
                c_api::set_pin_failed(pin.rva);
                break;
            }
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
