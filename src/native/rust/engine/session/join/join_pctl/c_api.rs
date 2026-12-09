//! What the C unit sees of join pctl while C code still reads it (tools/dev/rust_shell.py), and what join pctl
//! takes from its C neighbours: X4's controller, the received package's LUA section, the admission pass.
use x4::Address;
use x4::c::*;
use x4::state::CText;

use super::state::STATE;
use super::types::{TEXT_BYTES, WORDS};
use super::{admission_arm, lines_encode, lua_export, status_write, words_apply};

/// The controller's finder (C's `unsigned char *(*)(void)`).
pub type ControllerFn = extern "C" fn() -> Address;

/// The controller: the C tests' finder when they set one, else X4's (C's jpctl_controller()).
pub fn find_controller() -> Address {
    match STATE.controller.get() {
        Some(find) => find(),
        None => player_controller(),
    }
}

/// The received package's LUA section (C's join_rx.t.lua, join_rx.t.lua_len); None when C's pointer is NULL.
pub fn package_lua() -> Option<&'static [u8]> {
    let text = package_lua_text();
    (!text.is_null()).then(|| slice(text.cast::<u8>(), package_lua_bytes()))
}

/// jpctl_apply_text for C: the C string up to its 0, read at most TEXT_BYTES far (longer is "shape" either way).
fn apply_text_c(text: *const c_char) -> c_int {
    let text = cstr_bounded(text, TEXT_BYTES).expect("jpctl_apply_text: text");
    flag(words_apply::apply_text(text))
}

/// jpctl_state for C: the saver's line into C's buffer.
fn state_c(out: *mut c_char, capacity: usize) -> c_int {
    let out = if capacity == 0 { &mut [][..] } else { slice_mut(out.cast::<u8>(), capacity) };
    lines_encode::encode_line(out)
}

/// jpctl_status for C: C's snprintf needs a buffer when the capacity is not 0.
fn status_c(out: *mut c_char, capacity: usize) -> c_int {
    assert!(!out.is_null() || capacity == 0, "jpctl_status: out");
    let mut row = x4::Row::begin_c(out, capacity);
    status_write::write_status(&mut row)
}

x4::c_api! {
    module "session/join/join_pctl" prefix x4jpc;
    state {
        jpctl_armed: c_int = STATE.armed;
        jpctl_written: u64 = STATE.written;
        jpctl_why: CText = STATE.why;
        jpctl_controller: Option<extern "C" fn() -> Address> = STATE.controller;
    }
    functions {
        fn jpctl_state(out: *mut c_char, capacity: usize) -> c_int = state_c(out, capacity);
        fn jpctl_apply_text(text: *const c_char) -> c_int = apply_text_c(text);
        fn jpctl_admit() = words_apply::admit();
        fn jpctl_arm() -> c_int = flag(admission_arm::arm());
        fn jpctl_status(out: *mut c_char, capacity: usize) -> c_int = status_c(out, capacity);
    }
    lua {
        lua_join_pctl = lua_export::join_pctl;
        lua_join_pctl_state = lua_export::join_pctl_state;
        lua_join_pctl_status = lua_export::join_pctl_status;
    }
    imports {
        fn player_controller() -> Address = "pilot_player_controller()";
        fn issued_tick() -> u64 = "stats.issued";
        fn package_lua_text() -> *const c_char = "join_rx.t.lua";
        fn package_lua_bytes() -> usize = "join_rx.t.lua_len";
        fn set_admit_extra() = "(void)(jadmit_extra = jpctl_admit)";
        fn set_admit_passes() = "(void)(join_admit_passes = jadmit_dispatch)";
        fn accept_ui() -> c_int = "accept_ui()";
        fn pctl_offset(i: c_uint) -> u16 = "pjoin_pctl_offsets[i]";
    }
    constants {
        PJOIN_PCTL_WORDS = WORDS;
    }
}
