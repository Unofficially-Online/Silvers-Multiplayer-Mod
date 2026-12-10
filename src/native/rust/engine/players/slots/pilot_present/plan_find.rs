//! The UI's game plan byte: the UI manager's presenter and its first-person byte (pres_plan_presenter).
use x4::{Address, data, image};

use super::c_api;

/// The UI manager's presenter and its game plan byte (1 first person, 0 cockpit); None when a read fails or a
/// pointer is NULL.
pub fn presenter() -> Option<(Address, u8)> {
    let manager_at = image::address_in(c_api::native_base(), data::ui_manager::global::INSTANCE.rva);
    let manager = manager_at.read::<Address>().filter(|m| !m.is_null())?;
    let presenter =
        manager.offset(data::ui_manager::proposed::PRESENTER).read::<Address>().filter(|p| !p.is_null())?;
    let flag = presenter.offset(data::ui_presenter::proposed::FIRST_PERSON).read::<u8>()?;
    Some((presenter, flag))
}
