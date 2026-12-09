//! Body: one physics body of a fixture ship as text (diagnostic, read only).
//! Follows the object's body record to its Jolt body and prints the flags, the pose, the motion properties, the
//! record's velocity and delta words, the body's meta words and its shape type: the probe logs it as BODY rows.
//! Turn on: native_gate_body_diag (off by default).
//! Limits: raw motion words are not a portable digest; interpret only fields whose meaning is known.
//! History: docs/native/history/body.md
mod body_read;
pub mod c_api;
mod lua_export;
mod text_write;
