//! Lookup and validation against the single registration table used by C and the native tests.
use ::x4::thunk::Slot;

use super::c_api;

/// Number of entries in the shared registration table for parameter tracing and attention.
pub const RECIPE_COUNT: u32 = 2;
/// Space occupied by the return jump after the copied prologue.
const RETURN_BYTES: u32 = 13;

/// Index of the first recipe for this slot.
pub fn find(offset: u32) -> Option<u32> {
    (0..RECIPE_COUNT).find(|&i| c_api::recipe(i).offset == offset)
}

/// Validate a record while the registration lock holds its page base stable.
pub fn valid(i: u32, offset: u32, base: u64) -> bool {
    let recipe = c_api::recipe(i);
    Slot::at(offset).ready()
        && c_api::begin(i) == offset
        && c_api::end(i) == offset + recipe.prefix_size + RETURN_BYTES
        && c_api::info(i) == offset + recipe.info_offset
        && (c_api::registered(i) == 0 || c_api::registered(i) == base)
}
