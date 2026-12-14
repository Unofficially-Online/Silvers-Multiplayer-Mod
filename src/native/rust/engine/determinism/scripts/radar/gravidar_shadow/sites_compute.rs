//! The bytes of our code (the stub page's start) and of X4's three sites, X4's or ours (C: gshadow_code and the
//! gshadow_*_bytes builders), and whether a page reaches every site.
use x4::Address;
use x4::data::{avoidance_cache, gravidar};
use x4::patch::rel32;

use super::c_api;
use super::state::STATE;
use super::types::{
    CODE_BYTES, CREATE_ORIGINAL, CREATE_STUB, CREATE_STUB_BYTES, ENTRY_HEAD, ENTRY_STUB, REACH_MARGIN,
    READ_STUB, TRAMPOLINE,
};

/// `jmp [rip+0]` before an 8-byte target.
const JUMP_HEAD: [u8; 6] = [0xff, 0x25, 0, 0, 0, 0];
/// `int3`, what fills the rest.
const INT3: u8 = 0xcc;
/// The create stub's head: sub rsp,0x28; mov rcx,[rsi+0x28]; mov rdx,r13; mov r8,r14; mov rax,imm64.
const CREATE_HEAD: [u8; 16] =
    [0x48, 0x83, 0xec, 0x28, 0x48, 0x8b, 0x4e, 0x28, 0x4c, 0x89, 0xea, 0x4d, 0x89, 0xf0, 0x48, 0xb8];
/// Its tail: call rax; add rsp,0x28; mov dword [rsp+0x28],0x10 (the displaced store, in the maker's frame); ret.
const CREATE_TAIL: [u8; 15] =
    [0xff, 0xd0, 0x48, 0x83, 0xc4, 0x28, 0xc7, 0x44, 0x24, 0x28, 0x10, 0, 0, 0, 0xc3];
/// The opcode of `call rel32`.
const CALL_OPCODE: u8 = 0xe8;
/// The opcode of `jmp rel32`.
const JUMP_OPCODE: u8 = 0xe9;
/// `nop dword [rax]` after the create site's call.
const NOP3: [u8; 3] = [0x0f, 0x1f, 0x00];

/// The refresh's call of the lookup (C's GSHADOW_READ_SITE).
pub fn read_site() -> Address {
    x4::image::address(avoidance_cache::site::REFRESH_UNIT_LOOKUP_SITE.rva)
}

/// The create path's store in the maker (C's GSHADOW_CREATE_SITE).
pub fn create_site() -> Address {
    x4::image::address(gravidar::proposed::site::NEW_PASSIVE_UNIT_CREATE_SITE.rva)
}

/// The lookup's entry (C's GSHADOW_LOOKUP).
pub fn lookup() -> Address {
    x4::image::address(gravidar::function::FIND_UNIT.rva)
}

/// The stub page's start; NULL before it exists (C's gshadow_page).
pub fn page_start() -> Address {
    STATE.page.get().and_then(|page| page.address_at(0)).unwrap_or(Address::NULL)
}

/// `bytes` at `at` of `out`.
fn put(out: &mut [u8; CODE_BYTES], at: u32, bytes: &[u8]) {
    let at = at as usize;
    out[at..at + bytes.len()].copy_from_slice(bytes);
}

/// Our code: the lookup's jump, the create path's call (its frame described for the unwinder), the entry's jump
/// and the trampoline back into X4's lookup (C's gshadow_code).
pub fn code() -> [u8; CODE_BYTES] {
    let mut out = [INT3; CODE_BYTES];
    put(&mut out, READ_STUB, &JUMP_HEAD);
    put(&mut out, READ_STUB + 6, &(c_api::lookup_hook() as u64).to_le_bytes());
    put(&mut out, CREATE_STUB, &CREATE_HEAD);
    put(&mut out, CREATE_STUB + 16, &(c_api::replacing_hook() as u64).to_le_bytes());
    put(&mut out, CREATE_STUB + 24, &CREATE_TAIL);
    put(&mut out, ENTRY_STUB, &JUMP_HEAD);
    put(&mut out, ENTRY_STUB + 6, &(c_api::entry_hook() as u64).to_le_bytes());
    put(&mut out, TRAMPOLINE, &ENTRY_HEAD);
    put(&mut out, TRAMPOLINE + 5, &JUMP_HEAD);
    put(&mut out, TRAMPOLINE + 11, &(lookup().offset(ENTRY_HEAD.len()).value() as u64).to_le_bytes());
    out
}
const _: () = assert!(
    CREATE_STUB + 16 + 8 + 15 == CREATE_STUB + CREATE_STUB_BYTES
        && CREATE_STUB + CREATE_STUB_BYTES <= ENTRY_STUB
        && ENTRY_STUB + 14 <= TRAMPOLINE
        && TRAMPOLINE as usize + 19 <= CODE_BYTES
);

/// A rel32 keeps the margin from the 32-bit limits.
fn within_reach(d: i64) -> bool {
    d > i64::from(i32::MIN) + REACH_MARGIN && d < i64::from(i32::MAX) - REACH_MARGIN
}

/// Every site reaches `page` with a rel32 (C's gshadow_reach).
pub fn reach(page: Address) -> bool {
    within_reach(rel32(read_site(), page))
        && within_reach(rel32(create_site(), page))
        && within_reach(rel32(lookup(), page))
}

/// The refresh call's rel32: to our stub, or X4's to the lookup (C's gshadow_read_bytes).
pub fn read_bytes(ours: bool) -> [u8; 4] {
    let d = if ours {
        rel32(read_site(), page_start().offset(READ_STUB as usize)) as i32
    } else {
        let after = x4::image::address(avoidance_cache::site::REFRESH_UNIT_LOOKUP_SITE.rva + 5);
        (lookup().value() as i64).wrapping_sub(after.value() as i64) as i32
    };
    d.to_le_bytes()
}

/// The create site's 8 bytes: X4's store, or our call and a 3-byte nop (C's gshadow_create_bytes).
pub fn create_bytes(ours: bool) -> [u8; 8] {
    if !ours {
        return CREATE_ORIGINAL;
    }
    let d = (rel32(create_site(), page_start().offset(CREATE_STUB as usize)) as i32).to_le_bytes();
    [CALL_OPCODE, d[0], d[1], d[2], d[3], NOP3[0], NOP3[1], NOP3[2]]
}

/// The lookup entry's 5 bytes: X4's first instruction, or our jump (C's gshadow_entry_bytes).
pub fn entry_bytes(ours: bool) -> [u8; 5] {
    if !ours {
        return ENTRY_HEAD;
    }
    let d = (rel32(lookup(), page_start().offset(ENTRY_STUB as usize)) as i32).to_le_bytes();
    [JUMP_OPCODE, d[0], d[1], d[2], d[3]]
}
