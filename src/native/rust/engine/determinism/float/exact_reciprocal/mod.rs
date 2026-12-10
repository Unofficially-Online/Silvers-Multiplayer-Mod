//! Exact reciprocal: X4's approximate 1/x and 1/sqrt(x) instructions (rcpss, rsqrtss) become exact division and
//! square root, the same bits on Intel and AMD. Each generated window of X4's code starts with a jmp to its
//! trampoline in our region, written with every other thread frozen. Stop 157. On in every session:
//! native_gate_exact_reciprocal = true. Kept C: the window table, the shared emitter, the thread freezer.
//! C twin: determinism/float/exact_reciprocal.h.

pub mod c_api;

mod bytes_write;
mod lua_export;
mod region_write;
mod site_verify;
mod state;
mod status_write;
mod types;
mod view_restore;
mod windows_arm;
mod windows_find;
mod windows_install;
mod windows_restore;
