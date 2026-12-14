//! The controller update's full pin and the recipe for calling through its copied prologue.
use x4::data::navigation_controller::proposed;
use x4::{mem, thunk};

/// The gate's trampoline for UpdateEngineParameters.
pub const UPDATE_TRAMPOLINE: thunk::Slot = thunk::Slot::at(320);

/// The full function required by params_install, distinct from the event listener.
pub fn update_matches() -> bool {
    mem::hash_ok_at(
        proposed::function::UPDATE_ENGINE_PARAMETERS.address(),
        proposed::UPDATE_ENGINE_PARAMETERS_SIZE,
        c"2db0c3a56629a30189d8112ee5e9dec726ddabec4805380cdb7e8a6ec4c2deff",
    )
}
