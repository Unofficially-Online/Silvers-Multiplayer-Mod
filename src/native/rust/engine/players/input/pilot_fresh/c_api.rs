//! What the C unit sees of pilot fresh while C code still reads it (tools/dev/rust_shell.py), and what it asks
//! of C: pilot stock's ring and cursor step, pilot native's live flag and image base, pilot early's unhex.
use core::ffi::c_void;

use x4::Address;
use x4::c::{c_char, c_int, c_uint, cstr, refer, slice_mut};
use x4::data::input;
use x4::state::CText;

use super::controller_note::note;
use super::types::{BYTES_MAX, FLAG_CURSOR, Local, RING};
use super::{lua_export as methods, report_seal as seal_report, state::STATE, status_write as status};

/// Pilot stock's own record of ring slot `index`, which this module writes the fresh cursor into.
pub fn local_at(index: u32) -> &'static Local {
    refer(local_pointer(index)).expect("pstk_locals")
}

/// Pilot native's image base (X4's image, or a test's stand-in) as an address.
pub fn pnat_base() -> Address {
    image_base()
}

/// Pilot early's unhex: the hex `text` into `out`, `n` set to the bytes written; false when it is not hex.
pub fn unhex(text: &[u8], out: &mut [u8], n: &mut u32) -> bool {
    unhex_raw(text.as_ptr().cast(), text.len(), out.as_mut_ptr(), out.len(), n) != 0
}

/// Whether this client's own input is captured now (pilot stock).
pub fn pstk_capturing() -> bool {
    capturing() != 0
}

/// Whether this client's controls are active: pilot stock's value (1 active, 0 not, -1 not decided yet).
pub fn pstk_local_active() -> i32 {
    local_active()
}

/// Whether the client's window is in front (pilot stock).
pub fn pstk_focused() -> bool {
    focused() != 0
}

/// Whether pilot native is live.
pub fn pnat_is_live() -> bool {
    live() != 0
}

/// Whether the adaptive wire is on.
pub fn wire_adaptive() -> bool {
    adaptive() != 0
}

/// Whether the Lua call came from the UI (accept_ui).
pub fn accept_ui() -> bool {
    accept() != 0
}

x4::c_api! {
    module "players/input/pilot_fresh" prefix x4pfresh;
    state {
        pfresh_on: i32 = STATE.on;
        pfresh_controller: *mut c_void = STATE.controller;
        pfresh_vtable: *mut c_void = STATE.vtable;
        pfresh_tick: u64 = STATE.tick;
        pfresh_read: u64 = STATE.read;
        pfresh_changed: u64 = STATE.changed;
        pfresh_refused: u64 = STATE.refused;
        pfresh_why: CText = STATE.why;
    }
    functions {
        fn pfresh_note(controller: *mut c_void) = note(Address::new(controller as usize));
        fn pfresh_seal(tick: u64, blob: *mut c_char) = seal(tick, blob);
        fn pfresh_status(out: *mut c_char, capacity: usize) -> c_int = x4::c::row(out, capacity, status::status);
    }
    lua {
        lua_pilot_fresh = methods::pilot_fresh;
    }
    imports {
        fn accept() -> c_int = "accept_ui()";
        fn image_base() -> Address = "pnat_base";
        fn live() -> c_int = "pnat_is_live()";
        fn focused() -> c_int = "pstk_focused()";
        fn capturing() -> c_int = "pstk_capturing";
        fn local_active() -> c_int = "pstk_local_active";
        fn adaptive() -> c_int = "wire_adaptive";
        fn stats_issued() -> u64 = "stats.issued";
        fn pstk_cursor_run(controller: Address, scope: u32) = "pstk_cursor_run(controller, scope)";
        fn local_pointer(index: u32) -> *const Local = "&pstk_locals[index]";
        fn unhex_raw(text: *const c_char, length: usize, out: *mut u8, capacity: usize, n: *mut c_uint) -> c_int =
            "pearly_unhex(text, length, out, capacity, n)";
    }
    constants {
        PSTK_RING = RING;
        PSTK_BYTES_MAX = BYTES_MAX;
        PSTK_FLAG_CURSOR = FLAG_CURSOR;
        PNAT_INPUT = input::global::MANAGER.rva;
    }
    layouts {
        type pstk_local = Local { capture: capture, apply: apply, length: length, used: used, bytes: bytes };
    }
}

/// The report's proposal text `blob` (a C string) edited in place by the seal.
fn seal(tick: u64, blob: *mut c_char) {
    // C's strlen(blob) comes after the early checks: a NULL blob faults only there.
    seal_report::seal(tick, || {
        let length = cstr(blob).expect("pfresh_seal blob").len();
        slice_mut(blob.cast::<u8>(), length)
    });
}
