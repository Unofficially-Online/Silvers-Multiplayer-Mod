//! What the C unit sees of swarm seed while C code still reads it (tools/dev/rust_shell.py).
use x4::Row;
use x4::c::{c_char, c_int};
use x4::data::randomized_formation_shape::proposed::{pin, site};

use super::state::STATE;
use super::types::{ORIGINAL, PATCHED};
use super::{lua_export, session_arm, status_write};

/// The one-byte interlocked swap at the site (the kept C part swseed_swap).
pub fn swap(expected: u8, value: u8) -> bool {
    swap_c(expected, value) != 0
}

/// A status method may answer now (core/gate.c).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// Build a status row into `out` (cleared first) and pass its answer through C's srow_done, as the Lua method does.
pub fn status_done(out: &mut [u8], build: impl FnOnce(&mut Row<'_>) -> c_int) -> c_int {
    out[0] = 0;
    let answer = {
        let mut row = Row::begin(out);
        build(&mut row)
    };
    srow_done_c(out.as_mut_ptr().cast::<c_char>(), out.len(), answer)
}

x4::c_api! {
    module "determinism/random/swarm_seed" prefix x4swseed;
    state {
        swseed_installed: c_int = STATE.installed;
        swseed_why: *const c_char = STATE.why;
    }
    functions {
        fn swseed_arm() -> c_int = x4::c::flag(session_arm::arm());
        fn swseed_pin() -> c_int = x4::c::flag(session_arm::pin_verify());
        fn swseed_site() -> u8 = session_arm::site_read();
        fn swseed_restore() = session_arm::restore();
        fn swseed_status(out: *mut c_char, capacity: usize) -> c_int =
            x4::c::row_length(out, capacity, status_write::status_write);
    }
    lua {
        lua_swarm_seed = lua_export::swarm_seed;
        lua_swarm_seed_status = lua_export::swarm_seed_status;
    }
    imports {
        fn swap_c(expected: u8, value: u8) -> c_int = "swseed_swap(expected, value)";
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn srow_done_c(out: *mut c_char, capacity: usize, answer: c_int) -> c_int =
            "srow_done(\"swarm_seed_status\", out, capacity, answer)";
    }
    constants {
        SWSEED_FN = pin::MEMBER_OFFSET_WHOLE.rva;
        SWSEED_FN_SIZE = pin::MEMBER_OFFSET_WHOLE.size;
        SWSEED_SITE = site::SEED_IMUL_E9D689.rva;
        SWSEED_ORIGINAL = ORIGINAL;
        SWSEED_PATCHED = PATCHED;
    }
    c_includes {
        "determinism/random/swarm_seed/c_kept.h";
    }
}
