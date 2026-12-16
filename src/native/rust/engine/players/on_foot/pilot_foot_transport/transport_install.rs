//! Install and restore: pins checked, the carry's call site re-pointed through pilot_present's site install, then
//! the dispatch's vtable slot swapped (the site back when the swap fails); off: both back.
use x4::c::c_int;
use x4::data::{
    component, container, entity, perform_transporter_transition_event, transport_player_to_target_action,
};

use super::c_api;
use super::state::STATE;
use super::types::{ConnectionFn, RelativeFn, RoomFn};

/// The five pins of X4's code the wrappers rely on (C's hash_ok chain, in its order).
fn pinned() -> bool {
    c_api::pin_holds(&perform_transporter_transition_event::function::DISPATCH)
        && c_api::pin_holds(&container::proposed::function::HANDLE_TRANSPORTER_TRANSITION)
        && c_api::pin_holds(&transport_player_to_target_action::proposed::function::EXECUTE)
        && c_api::pin_holds(&component::proposed::function::CONNECTION_TRANSFORM)
        && c_api::pin_holds(&component::proposed::pin::TRANSFORM_RELATIVE_TO_WHOLE)
}

/// on: pins checked, the carry's call site and the dispatch's vtable slot re-pointed; off: both back
/// (pftr_install).
pub fn install(on: bool) {
    if on && c_api::installed() == 0 {
        if c_api::room_installed() == 0
            || c_api::pnat_base().is_null()
            || (c_api::slots_page().is_null() && c_api::slots_page_alloc().is_null())
        {
            return;
        }
        if !pinned() || c_api::bind_effects() == 0 {
            return;
        }
        STATE
            .connection
            .set(Some(component::proposed::function::CONNECTION_TRANSFORM.as_c_fn::<ConnectionFn>()));
        STATE
            .relative
            .set(Some(component::proposed::pin::TRANSFORM_RELATIVE_TO_WHOLE.as_c_fn::<RelativeFn>()));
        STATE
            .room_handler
            .set(Some(entity::proposed::function::TRANSPORT_TO_ROOM_AT_OFFSET.as_c_fn::<RoomFn>()));
        for wait in &STATE.waits {
            wait.clear();
        }
        STATE.current.set(0);
        c_api::counters_clear();
        c_api::rest_clear();
        // X4LS_BOOTH_DOORS=0 restores the old door pass during a carry
        let mut setting = [0u8; 8];
        let off = x4::net::environment_variable(c"X4LS_BOOTH_DOORS", &mut setting) == 1 && setting[0] == b'0';
        c_api::doors_arm(c_int::from(!off));
        if c_api::site_install() == 0 {
            return;
        }
        if c_api::dispatch_slot_take() == 0 {
            let _ = c_api::site_uninstall();
            return;
        }
        c_api::set_installed(1);
    } else if !on
        && c_api::installed() != 0
        && c_api::dispatch_slot_give() != 0
        && c_api::site_uninstall() != 0
    {
        c_api::set_installed(0);
    }
}
