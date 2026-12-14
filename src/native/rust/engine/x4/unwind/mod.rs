//! The image's exception directory, stack metadata, cached recipes and walk diagnostics.
//! Windows registration and the frames that capture or unwind a context stay in the core.
mod audit;
mod c_api;
mod codes;
mod directory;
mod frame;
mod lua_export;
mod recipe;
mod registration;
mod status_write;
mod x4_needs;
