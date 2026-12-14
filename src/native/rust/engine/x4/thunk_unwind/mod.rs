//! Checks for slots with stack adjustments on the shared thunk page.
mod c_api;
mod recipe_check;

pub(super) use ::x4::thunk::types::UnwindRecipe;
