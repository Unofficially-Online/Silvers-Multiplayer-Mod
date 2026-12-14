//! AI director's interpreter call and the gate's matching thunk recipe.
use x4::data::ai_director;
use x4::{Address, image, thunk};

/// The jump to ai_run in the gate's thunk page.
pub const AI_RUN: thunk::Slot = thunk::Slot::at(128);

/// The sixteen-byte word containing the interpreter call.
pub fn call_word() -> Address {
    image::address(ai_director::site::MOVE_EXEC_STATE_RUN_CALL_WORD.rva)
}

/// Return address of the AI director's call on the loaded build.
pub fn run_return() -> Address {
    image::address(ai_director::MOVE_EXEC_STATE_RUN_RETURN)
}

/// Change the call's displacement without touching its opcode or the rest of the word.
pub fn set_displacement(at: Address, relative: i32) {
    at.offset(7).store_plain(relative);
}
