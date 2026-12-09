//! Install and restore: X4's functions taken after their pins, the check hooked before each slot's Move.
use x4::data::{entity, nav_helper, nav_mesh_cache, player};

use super::c_api::{self, HelperFn, RemoveFn, WalkableFn};
use super::state::STATE;

/// on: pins checked, X4's functions taken, the check hooked before each slot's Move; off: unhooked
/// (pfagent_install). A pin that differs leaves it off.
pub fn install(on: bool) {
    if on && c_api::installed() == 0 {
        let pins = [
            &entity::proposed::pin::WALKABLE_ROOM,
            &nav_mesh_cache::proposed::function::WALKABLE_NAV_HELPER,
            &nav_helper::proposed::function::REMOVE_AGENT,
            &player::proposed::pin::MOVE_CROWD_AGENT_PART,
        ];
        if !pins.iter().all(|pin| c_api::pin_holds(pin)) {
            return;
        }
        STATE.walkable.set(Some(entity::proposed::function::WALKABLE_ROOM_75B5F0.as_c_fn::<WalkableFn>()));
        STATE.helper.set(Some(nav_mesh_cache::proposed::function::WALKABLE_NAV_HELPER.as_c_fn::<HelperFn>()));
        STATE.remove.set(Some(nav_helper::proposed::function::REMOVE_AGENT.as_c_fn::<RemoveFn>()));
        for place in &STATE.places {
            place.clear();
        }
        c_api::set_hook(1);
        c_api::set_installed(1);
    } else if !on && c_api::installed() != 0 {
        c_api::set_hook(0);
        c_api::set_installed(0);
    }
}
