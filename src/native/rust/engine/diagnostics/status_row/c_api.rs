//! What the C unit sees of the status row cut: srow_done, called by every Lua status method (and the core's
//! Row through its bridge), the counts tests read, the status row.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use x4::c::*;

use super::state::STATE;
use super::types::{NAME, NAMES};
use super::{lua_export, rows_cut, status_write};

/// C's SROW_NAMES by its C name (an array length).
const SROW_NAMES: usize = NAMES;
/// C's SROW_NAME by its C name (an array length).
const SROW_NAME: usize = NAME;

x4::c_api! {
    module "diagnostics/status_row" prefix x4srow;
    state {
        srow_cuts: Volatile<i64> = STATE.cuts;
        srow_names: [[c_char; SROW_NAME]; SROW_NAMES] = STATE.names;
        srow_name_cuts: [u64; SROW_NAMES] = STATE.name_cuts;
        srow_name_count: c_uint = STATE.name_count;
        srow_unnamed: u64 = STATE.unnamed;
    }
    functions {
        fn srow_done(name: *const c_char, out: *mut c_char, capacity: usize, n: c_int) -> c_int =
            rows_cut::done(x4::CText::from_c(name), slice_mut(out.cast::<u8>(), capacity), n);
        fn srow_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::status);
    }
    lua {
        lua_status_rows_status = lua_export::status_rows_status;
    }
    constants {
        SROW_NAMES = NAMES;
        SROW_NAME = NAME;
    }
}
