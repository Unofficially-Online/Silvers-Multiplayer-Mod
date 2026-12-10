//! The six functions the view relies on, pinned whole (udv_pins).
use x4::data::{lua, user_data};
use x4::pin_ok;

/// X4's userdata lookup, set and remove and the three UI exports are the 9.00 bytes (udv_pins).
pub fn pins() -> bool {
    pin_ok(&user_data::proposed::function::USERDATA_LOOKUP)
        && pin_ok(&user_data::proposed::function::USERDATA_SET)
        && pin_ok(&user_data::proposed::pin::USERDATA_REMOVE)
        && pin_ok(&lua::proposed::function::GET_USER_DATA)
        && pin_ok(&lua::proposed::function::GET_USER_DATA_SIGNED)
        && pin_ok(&lua::proposed::function::SET_USER_DATA)
}
