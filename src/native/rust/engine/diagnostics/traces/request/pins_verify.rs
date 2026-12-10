//! The pins of the pilot inputs' install: every function the six requests pass through, in C's order.
use x4::data::{constants, jpm_omega, navigation_agent, steering_behaviour, steering_flight_control_model};
use x4::pin_ok;

use super::c_api::update_unpatched;

/// Every pin holds, the agent update's as before the travel snapshot's one-byte patch (request_pins).
pub fn pins() -> bool {
    pin_ok(&x4::data::velocity_controller::function::REQUEST)
        && pin_ok(&jpm_omega::proposed::function::HELPER_1A051AC)
        && pin_ok(&steering_flight_control_model::proposed::pin::STEP_WHOLE)
        && pin_ok(&navigation_agent::proposed::function::PREPARE_SOLVER)
        && pin_ok(&steering_behaviour::proposed::function::REACHED_BY_DISTANCE_TEST)
        && pin_ok(&steering_behaviour::proposed::pin::REACHED_BY_RADIUS_AND_HEADING_TEST)
        && pin_ok(&navigation_agent::proposed::function::SWITCH_ZONE)
        && update_unpatched(&navigation_agent::function::UPDATE)
        && pin_ok(&navigation_agent::function::APPEND_QUEUED_FLIGHT_POINT)
        && pin_ok(&navigation_agent::function::CHECK_PATH_TARGETS)
        && pin_ok(&steering_flight_control_model::proposed::pin::STEP_REQUEST_CALL_1)
        && pin_ok(&steering_flight_control_model::proposed::pin::STEP_REQUEST_CALL_2)
        && pin_ok(&steering_flight_control_model::proposed::pin::STEP_REQUEST_CALL_3)
        && pin_ok(&steering_flight_control_model::proposed::pin::STEP_REQUEST_CALL_4)
        && pin_ok(&steering_flight_control_model::proposed::pin::STEP_REQUEST_CALL_5)
        && pin_ok(&steering_flight_control_model::proposed::pin::STEP_REQUEST_CALL_6)
        && pin_ok(&constants::proposed::pin::CONSTANT_DOUBLE_0_0001)
}
