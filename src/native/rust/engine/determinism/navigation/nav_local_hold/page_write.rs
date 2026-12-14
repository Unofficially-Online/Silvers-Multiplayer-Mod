//! Our page near X4's refresh and what X4's entry holds: the page's code (the stub's jump to the hook, the
//! trampoline), its reach, the search, the write and its check, our jump's bytes, the entry's state and the
//! pins (C: nrw_code, nrw_reach, nrw_alloc_page, nrw_write_page, nrw_page_ok, nrw_patch_bytes, nrw_state,
//! nrw_pins).
use x4::data::navigation_controller;
use x4::facts::Function;
use x4::patch::CodePage;
use x4::{Address, image};

use super::c_api;
use super::state::STATE;
use super::types::{
    ABSOLUTE_JUMP, ABSOLUTE_JUMP_HEAD, CODE, Entry, HEAD, INT3, JUMP_OPCODE, PAGE, REACH_MARGIN, STUB,
    TRAMPOLINE,
};

/// The whole of X4's RefreshFromPathingState, pinned (C's NRW_ENTRY / NRW_SIZE / NRW_SHA); its entry is
/// the hooked one.
pub const WHOLE: &Function = &navigation_controller::proposed::pin::REFRESH_FROM_PATHING_STATE_WHOLE;
/// Bytes of the pinned function.
const WHOLE_BYTES: usize = WHOLE.size as usize;

/// X4's entry in the running image (C's X4P(NRW_ENTRY)).
pub fn entry() -> Address {
    image::address(WHOLE.rva)
}

/// `jmp [rip+0]; dq target` at the start of `out`.
fn absolute_jump(out: &mut [u8], target: usize) {
    out[..ABSOLUTE_JUMP_HEAD.len()].copy_from_slice(&ABSOLUTE_JUMP_HEAD);
    out[ABSOLUTE_JUMP_HEAD.len()..ABSOLUTE_JUMP].copy_from_slice(&(target as u64).to_le_bytes());
}

/// The page's code: int3, the stub's jump to the hook, then the trampoline (X4's first instruction, a jump on
/// into X4 past it).
fn code() -> [u8; CODE] {
    let mut out = [INT3; CODE];
    absolute_jump(&mut out[STUB..], c_api::hook_entry().value());
    out[TRAMPOLINE..TRAMPOLINE + HEAD].copy_from_slice(&c_api::original());
    absolute_jump(&mut out[TRAMPOLINE + HEAD..], image::address(WHOLE.rva + HEAD as u32).value());
    out
}

/// The distance of our jump at the entry to the stub of the page at `page`.
fn rel_to(page: Address) -> i64 {
    (page.value() as i64 + STUB as i64).wrapping_sub(entry().value() as i64 + HEAD as i64)
}

/// The page at `page` lies within a rel32 jump of the entry, with room at either end.
fn reaches(page: Address) -> bool {
    let d = rel_to(page);
    d > i64::from(i32::MIN) + REACH_MARGIN && d < i64::from(i32::MAX) - REACH_MARGIN
}

/// A page near X4's code that the entry reaches, searched outward in 64 KiB steps from the entry's own block;
/// NULL when none.
pub fn page_near() -> Address {
    CodePage::<PAGE>::near(WHOLE, |page| reaches(page.address_at(0).expect("the page's start")))
        .map_or(Address::NULL, |page| Address::new(page.as_c() as usize))
}

/// Our page written: int3 over it, the code at its start, made execute-read.
pub fn page_write() -> bool {
    CodePage::<PAGE>::from_c(STATE.hook.page.get().as_c())
        .is_some_and(|page| page.write(|writer| writer.fill_int3(0, PAGE as u32) && writer.copy(0, &code())))
}

/// Our page exists and holds the code.
pub fn page_ok() -> bool {
    CodePage::<PAGE>::from_c(STATE.hook.page.get().as_c()).is_some_and(|page| page.holds(0, &code()))
}

/// Our jump at the entry: to the stub of our page.
pub fn patch_bytes() -> [u8; HEAD] {
    let rel = rel_to(STATE.hook.page.get()) as i32;
    let mut out = [JUMP_OPCODE; HEAD];
    out[1..].copy_from_slice(&rel.to_le_bytes());
    out
}

/// What the entry holds now: X4's bytes, our jump (only with a page that reaches), or anything else.
pub fn entry_state() -> Entry {
    let now = entry().load_plain::<[u8; HEAD]>();
    if now == c_api::original() {
        return Entry::X4;
    }
    let page = STATE.hook.page.get();
    if !page.is_null() && reaches(page) && now == patch_bytes() {
        return Entry::OURS;
    }
    Entry::OTHER
}

/// X4's whole function is the pinned one, read through the gate's view, and it begins with X4's first
/// instruction.
pub fn pins() -> bool {
    let mut body = [0u8; WHOLE_BYTES];
    c_api::read_local(entry(), &mut body)
        && x4::mem::hash_ok(&body, WHOLE.sha())
        && body[..HEAD] == c_api::original()
}
