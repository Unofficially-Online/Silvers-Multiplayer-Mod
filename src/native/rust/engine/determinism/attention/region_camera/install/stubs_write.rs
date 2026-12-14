//! Build the camera's stub page in one protected session with the simulation passes parked.
use x4::{image, patch};

use super::super::c_api;
use super::super::policy_thunks_write::thunk_bytes;
use super::super::sites::forms_read;
use super::super::types::{CALLS, JUMP_STRIDE, JUMPS, SITES, STUB_SIZE, THUNK_SIZE, object};
use super::super::x4_needs::{CALL_SITES, JUMP_SITES};
use super::{jump_thunks_write, stubs_check};

/// Replay the argument moves and jump via the following absolute address. Leave the rest of the slot alone.
fn write_calls() {
    for i in 0..CALLS {
        let count = stubs_check::move_bytes(i) as usize;
        let target = c_api::stub_target(i);
        let stub = forms_read::stub(i);
        let moves = CALL_SITES.at(i as usize).moves;
        for (offset, &byte) in moves[..count].iter().enumerate() {
            stub.offset(offset).store_plain(byte);
        }
        let jump = stub.offset(count);
        jump.store_plain([0xff_u8, 0x25, 0, 0, 0, 0]);
        jump.offset(6).store_plain(target);
    }
}

/// Leave a refused policy slot filled with breakpoints and stop before the next object.
fn write_policies() -> bool {
    for i in 0..SITES as u32 {
        if c_api::site_object(i) == object::NONE {
            continue;
        }
        let code = forms_read::thunk(i).expect("object on a writable stub page");
        code.store_plain([0xcc_u8; THUNK_SIZE]);
        if thunk_bytes(i, code) == 0 {
            return false;
        }
    }
    true
}

/// Jump slots also start filled with breakpoints. An empty jump does not abort the session.
fn write_jumps() {
    for i in 0..JUMPS {
        let code = forms_read::jump_stub(i).expect("writable stub page");
        code.store_plain([0xcc_u8; JUMP_STRIDE as usize]);
        let resume = image::address(JUMP_SITES.at(i as usize).resume);
        jump_thunks_write::write(i, code, resume);
    }
}

/// Restore the incoming protection without a flush on refusal. Always flush after the final RX attempt.
pub fn write() -> bool {
    let Some(old) = patch::protect_code(c_api::stubs(), STUB_SIZE, patch::PAGE_READWRITE) else {
        return false;
    };
    write_calls();
    if !write_policies() {
        let _ = patch::protect_code(c_api::stubs(), STUB_SIZE, old);
        return false;
    }
    write_jumps();
    let ready = patch::protect_code(c_api::stubs(), STUB_SIZE, patch::PAGE_EXECUTE_READ).is_some();
    patch::flush_code(c_api::stubs(), STUB_SIZE);
    ready
}
