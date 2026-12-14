//! Decimal: X4's two readers of saved numbers (64-bit and 32-bit value lists) become one correctly rounded reader,
//! the same on every build, so a saved value loads to the same bits on Windows and Linux X4. Each reader entry's
//! first five bytes become a jmp to a 16-byte stub on our page near X4's code, written with every other thread
//! frozen and none inside the five bytes. Stop 159. On in every session: native_gate_decimal = true. Kept C: the
//! two readers (calls into portable_decimal.c), the table of the reader entries, the thread freezer.
//! C twin: determinism/float/decimal.h.

pub mod c_api;

mod entries_arm;
mod entries_restore;
mod entries_switch;
mod jump_bytes;
mod lua_export;
mod page_write;
mod site_verify;
mod state;
mod status_write;
mod types;
mod view_restore;
