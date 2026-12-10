//! X4's functions from the loaded image (production; tests set their own): the image as pilot native's base, then
//! the function tables of pilot native, stock piloting and the stock view, each entry in C's order.
use x4::data::{
    camera, component, game, input, input_config, options, player, player_controller, player_shoot_controller,
};
use x4::image;

use super::c_api::*;

/// pnat_use_image: the image as pnat_base, then pnat_fn, pstk_fn, pview_fn and stock's handler addresses.
pub fn use_image() {
    set_base_to_image();
    set_native_refresh(player_controller::proposed::function::REFRESH_CONTEXTS.entry());
    set_native_controller(game::proposed::function::PLAYER_CONTROLLER.entry());
    set_native_option(options::proposed::function::GET_BOOL.entry());
    set_native_steer_mode(input::proposed::function::SET_MOUSE_STEERING_MODE.entry());
    set_native_steer_direct(input::proposed::function::SET_DIRECT_MOUSE_STEERING.entry());
    set_native_steer_reset(input::proposed::function::RESET_CURSOR_MODE.entry());
    set_native_throttle(player_controller::proposed::function::THROTTLE_STEP.entry());
    set_native_match_reset(player_controller::proposed::function::MATCH_SPEED_RESET.entry());
    set_native_state_handler(player_controller::proposed::function::STATE_HANDLER.entry());
    set_native_range_handler(player_controller::proposed::function::RANGE_HANDLER.entry());
    set_native_space_original(player_controller::proposed::function::SPACE_CONTEXT_CALLBACK_D88710.entry());
    set_native_own_functions();
    set_stock_handoff(player_controller::proposed::function::TAKE_FLIGHT.entry());
    set_stock_release(player_controller::proposed::function::RELEASE_FLIGHT.entry());
    set_stock_started(player::proposed::function::POST_FLIGHT_STARTED.entry());
    set_stock_stopped(player::proposed::function::POST_FLIGHT_STOPPED.entry());
    set_stock_curve(image::address(input_config::proposed::rva::RESPONSE_CURVE));
    set_stock_authority(player_controller::proposed::function::AGENT_HAS_AUTHORITY.entry());
    set_stock_aim(player_shoot_controller::proposed::function::AIM.entry());
    set_stock_transform(component::proposed::function::GET_WORLD_TRANSFORM.entry());
    set_stock_ship(player::proposed::function::SHIP.entry());
    set_stock_ray(player::proposed::function::CAMERA_CURSOR_RAY.entry());
    set_stock_own_zone();
    set_view_fov(camera::proposed::function::FOV_FACTOR.entry());
    set_view_floating(camera::proposed::function::IS_FLOATING_VIEW.entry());
    set_view_own_portable();
    set_stock_handler_addresses();
}
