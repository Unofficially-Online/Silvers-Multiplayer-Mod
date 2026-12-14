//! Verify the exact bytes the camera emits for each kind of stub.
use x4::image;
use x4::patch::CodePage;

use super::super::c_api;
use super::super::sites::forms_read;
use super::super::types::{
    CALL_STRIDE, CALLS, JUMP_STRIDE, JUMP_STUBS, JUMPS, SITES, STUB_SIZE, THUNK_SIZE, THUNKS, object,
};
use super::super::x4_needs::{CALL_SITES, JUMP_SITES};

/// Number of argument bytes before a stub's absolute jump, including zero for an unknown call.
pub fn move_bytes(i: u32) -> u32 {
    if i >= CALLS {
        return 0;
    }
    let moves = CALL_SITES.at(i as usize).moves;
    match (moves[0], moves[3]) {
        (0, _) => 0,
        (_, 0) => 3,
        _ => 6,
    }
}

/// Check the moves and guarded target before either opcode byte. The four intervening bytes are ignored.
fn call_owned(page: CodePage<STUB_SIZE>, i: u32) -> bool {
    let count = move_bytes(i);
    let call = CALL_SITES.at(i as usize);
    if !page.holds(CALL_STRIDE * i, &call.moves[..count as usize]) {
        return false;
    }
    let jump = forms_read::stub(i).offset(count as usize);
    let Some(target) = jump.offset(6).read::<usize>() else {
        return false;
    };
    target == c_api::stub_target(i).value()
        && jump.load_plain::<u8>() == 0xff
        && jump.offset(1).load_plain::<u8>() == 0x25
}

/// Policy thunks occupy consecutive slots only for loads that have an object register.
fn policies_owned(page: CodePage<STUB_SIZE>) -> bool {
    let mut offset = THUNKS;
    for i in 0..SITES as u32 {
        if c_api::site_object(i) != object::NONE {
            let mut expected = [0; THUNK_SIZE];
            let count = c_api::policy_bytes(i, &mut expected);
            if count == 0 || !page.holds(offset as u32, &expected[..count]) {
                return false;
            }
            offset += THUNK_SIZE;
        }
    }
    true
}

/// Check only the emitted prefix, including an empty prefix for a zero-length jump.
fn jump_owned(page: CodePage<STUB_SIZE>, i: u32) -> bool {
    let mut expected = [0; JUMP_STRIDE as usize];
    let resume = image::address(JUMP_SITES.at(i as usize).resume);
    let count = c_api::jump_bytes(i, &mut expected, resume);
    page.holds(JUMP_STUBS as u32 + JUMP_STRIDE * i, &expected[..count])
}

/// Verify complete call coverage before inspecting either thunk area.
pub fn stubs_owned() -> i32 {
    let Some(page) = c_api::stub_page() else {
        return 0;
    };
    i32::from(
        (0..CALLS).all(|i| call_owned(page, i))
            && policies_owned(page)
            && (0..JUMPS).all(|i| jump_owned(page, i)),
    )
}
