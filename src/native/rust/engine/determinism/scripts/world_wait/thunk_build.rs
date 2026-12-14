//! The 64-byte stub on the gate's thunk page (thunk + 2752): X4's moved first instruction and a jump back into
//! the entry, then at +32 the jump to our hook that ai_wait_rng's entry patch aims at. Built while the page is
//! unpublished, checked on the published page (C's world_wait_build_thunk, world_wait_prepare_thunk,
//! world_wait_thunk_matches).
use x4::{Address, mem};

use super::c_api;
use super::entry_swap::entry;
use super::types::{
    HOOK_JUMP, HOOK_TARGET, JUMP_INDIRECT, RESUME_JUMP, RESUME_TARGET, STOLEN, STUB_AT, STUB_BYTES,
};

/// The stub for `entry` with the hook `target`: zeroes but for the moved instruction, the jump to entry + 5 and
/// the jump to `target` (C's world_wait_build_thunk).
pub fn stub(entry: Address, target: Address) -> [u8; STUB_BYTES] {
    let mut stub = [0u8; STUB_BYTES];
    stub[..STOLEN.len()].copy_from_slice(&STOLEN);
    stub[RESUME_JUMP..RESUME_JUMP + JUMP_INDIRECT.len()].copy_from_slice(&JUMP_INDIRECT);
    let resume = entry.offset(STOLEN.len()).value() as u64;
    stub[RESUME_TARGET..RESUME_TARGET + 8].copy_from_slice(&resume.to_le_bytes());
    stub[HOOK_JUMP..HOOK_JUMP + JUMP_INDIRECT.len()].copy_from_slice(&JUMP_INDIRECT);
    stub[HOOK_TARGET..HOOK_TARGET + 8].copy_from_slice(&(target.value() as u64).to_le_bytes());
    stub
}

/// The stub this module builds now: the running entry and world_wait_restore_call.
fn stub_now() -> [u8; STUB_BYTES] {
    stub(entry(), c_api::restore_call_address())
}

/// x4/thunk_emit.h owns the unpublished writable `page` here: no X4 entry jumps to it yet. An unarmed hook does
/// not depend on its pins (C's world_wait_prepare_thunk).
pub fn prepare(page: Address) {
    mem::own_copy(page.offset(STUB_AT).as_c(), &stub_now());
}

/// The thunk page exists, its stub's 64 bytes lie in one committed execute-read region and equal the stub built
/// now (C's world_wait_thunk_matches).
pub fn matches() -> bool {
    let expected = stub_now();
    let page = c_api::thunk_page();
    if page.is_null() {
        return false;
    }
    let at = page.offset(STUB_AT);
    if !c_api::region_execute_read(at, at.offset(STUB_BYTES)) {
        return false;
    }
    let mut actual = [0u8; STUB_BYTES];
    at.read_into(&mut actual) && actual == expected
}
