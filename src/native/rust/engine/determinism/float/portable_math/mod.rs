//! Portable math: X4's CRT math entries and sin/cos helpers run our library, the same bits on every CPU. Each
//! entry's first five bytes become a jmp to a 16-byte stub on a page within reach, which jumps on to the library
//! (src/native/portable_math, shared with Linux), written with every other thread frozen. Stop 156. On in every
//! session: native_gate_portable_math = true. Kept C: the replacements, the site table, the thread freezer.
//! C twin: determinism/float/portable_math.h.

use super::exact_reciprocal_sites::Window;

pub mod c_api;

mod bytes_write;
mod entries_arm;
mod entries_install;
mod entries_restore;
mod lua_export;
mod page_write;
mod shared;
mod site_verify;
mod state;
mod status_write;
mod trig_compute;
mod trig_kernel;
mod types;
mod view_restore;
