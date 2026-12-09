//! Dock controller state: a docking or undocking ship's flight state as one text field, exact to the bit.
//! The world census and the hot join compare this field, so every PC must agree on it.
//! Always on: the census and the join read it; the module only reads X4.
//! Limits: vector padding and pointers that differ per process are left out.
//! History: docs/native/history/dock.md
pub mod c_api;
mod controller_read;
mod pins_verify;
mod state;
mod text_write;
