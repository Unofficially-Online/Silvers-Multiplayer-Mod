//! Our code on the page, byte for byte the C's: the constructor stub at 0, the allocation stub with its
//! unwind data, a thunk per site; the page found near the image and checked whole (C: sinit_write_stub,
//! sinit_write_alloc_stub, sinit_write_unwind, sinit_write_thunk, sinit_write_page, sinit_thunk,
//! sinit_alloc_near, sinit_page_owned).
use x4::Address;
use x4::data::memory::function::ALLOCATE;
use x4::image::{address_in, p};
use x4::mem::own_slice;
use x4::patch::alloc_near as alloc_near_image;

use super::c_api::{alloc_post_address, pre_address, site};
use super::call_check::image;
use super::state::STATE;
use super::types::{
    ALLOC_PROLOG, ALLOC_STUB, CODE_BYTES, NEAR_ANCHOR, PAGE_BYTES, REACH_MARGIN, SITES, THUNK_BYTES, THUNKS,
    UNWIND,
};

/// The constructor stub up to sinit_pre's address: push rcx, rdx, r8, r9; sub rsp,0x68 (0x20 shadow, 4 xmm);
/// movdqu [rsp+0x20..0x50], xmm0..3; mov rdx,[rsp+0x88] (the return address); mov rax,
const PRE_HEAD: [u8; 44] = [
    0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xec, 0x68, 0xf3, 0x0f, 0x7f, 0x44, 0x24, 0x20, 0xf3,
    0x0f, 0x7f, 0x4c, 0x24, 0x30, 0xf3, 0x0f, 0x7f, 0x54, 0x24, 0x40, 0xf3, 0x0f, 0x7f, 0x5c, 0x24, 0x50,
    0x48, 0x8b, 0x94, 0x24, 0x88, 0x00, 0x00, 0x00, 0x48, 0xb8,
];
/// The constructor stub after it: call rax; mov r11,rax; movdqu xmm0..3 back; add rsp,0x68; pop r9; pop r8;
/// pop rdx; pop rcx; jmp r11.
const PRE_TAIL: [u8; 42] = [
    0xff, 0xd0, 0x49, 0x89, 0xc3, 0xf3, 0x0f, 0x6f, 0x44, 0x24, 0x20, 0xf3, 0x0f, 0x6f, 0x4c, 0x24, 0x30,
    0xf3, 0x0f, 0x6f, 0x54, 0x24, 0x40, 0xf3, 0x0f, 0x6f, 0x5c, 0x24, 0x50, 0x48, 0x83, 0xc4, 0x68, 0x41,
    0x59, 0x41, 0x58, 0x5a, 0x59, 0x41, 0xff, 0xe3,
];
/// The allocation stub up to the allocator's address (r11d = the site): sub rsp,0x38; mov rax,[rsp+0x60];
/// mov [rsp+0x20],rax (the fifth argument); mov [rsp+0x28],r11; mov [rsp+0x30],rcx; mov rax,
const ALLOC_HEAD: [u8; 26] = [
    0x48, 0x83, 0xec, 0x38, 0x48, 0x8b, 0x44, 0x24, 0x60, 0x48, 0x89, 0x44, 0x24, 0x20, 0x4c, 0x89, 0x5c,
    0x24, 0x28, 0x48, 0x89, 0x4c, 0x24, 0x30, 0x48, 0xb8,
];
/// Then: call rax (the site's rcx, rdx, r8, r9); mov rcx,rax; mov edx,[rsp+0x28]; mov r8,[rsp+0x30]; mov rax,
const ALLOC_MIDDLE: [u8; 16] =
    [0xff, 0xd0, 0x48, 0x89, 0xc1, 0x8b, 0x54, 0x24, 0x28, 0x4c, 0x8b, 0x44, 0x24, 0x30, 0x48, 0xb8];
/// Then, after sinit_alloc_post's address: call rax (returns the block); add rsp,0x38; ret.
const ALLOC_TAIL: [u8; 7] = [0xff, 0xd0, 0x48, 0x83, 0xc4, 0x38, 0xc3];
/// The allocation stub's UNWIND_INFO: version 1, prolog 4 bytes, one code: at 4, UWOP_ALLOC_SMALL of 0x38.
const UNWIND_INFO: [u8; 8] =
    [0x01, ALLOC_PROLOG, 0x01, 0x00, ALLOC_PROLOG, ((0x38 / 8 - 1) << 4) | 2, 0x00, 0x00];

/// `bytes` at `at` of `out`; the offset after them.
fn put(out: &mut [u8], at: usize, bytes: &[u8]) -> usize {
    out[at..at + bytes.len()].copy_from_slice(bytes);
    at + bytes.len()
}

/// The constructor stub calling `pre` into `out`; its length (C's sinit_write_stub).
pub fn write_stub(out: &mut [u8], pre: usize) -> usize {
    let n = put(out, 0, &PRE_HEAD);
    let n = put(out, n, &(pre as u64).to_le_bytes());
    put(out, n, &PRE_TAIL)
}

/// The allocation stub calling `allocator` then `post` into `out`; its length (C's sinit_write_alloc_stub).
pub fn write_alloc_stub(out: &mut [u8], allocator: usize, post: usize) -> usize {
    let n = put(out, 0, &ALLOC_HEAD);
    let n = put(out, n, &(allocator as u64).to_le_bytes());
    let n = put(out, n, &ALLOC_MIDDLE);
    let n = put(out, n, &(post as u64).to_le_bytes());
    put(out, n, &ALLOC_TAIL)
}

/// The allocation stub's length, as C measures it (a write into a scratch buffer).
pub fn alloc_stub_bytes() -> usize {
    write_alloc_stub(&mut [0u8; 96], 0, 0)
}

/// Site `i`'s thunk for a page that runs at `page`: mov r11d, i; jmp the allocation stub; int3 to its
/// 16 bytes (C's sinit_write_thunk).
fn write_thunk(out: &mut [u8], i: usize, page: usize) {
    out[..THUNK_BYTES].fill(0xcc);
    out[0] = 0x41;
    out[1] = 0xbb;
    out[2..6].copy_from_slice(&(i as u32).to_le_bytes());
    let runs = page + THUNKS + i * THUNK_BYTES;
    out[6] = 0xe9;
    let d = ((page + ALLOC_STUB) as isize).wrapping_sub((runs + 11) as isize) as i32;
    out[7..11].copy_from_slice(&d.to_le_bytes());
}

/// The whole page as it must be into `out` (a copy or the page), for a page at `at`; its length (C's
/// sinit_write_page).
pub fn write_page(out: &mut [u8], at: usize) -> usize {
    out[..CODE_BYTES].fill(0xcc);
    write_stub(out, pre_address());
    write_alloc_stub(&mut out[ALLOC_STUB..], address_in(image(), ALLOCATE.rva).value(), alloc_post_address());
    put(out, UNWIND, &UNWIND_INFO);
    for i in 0..SITES {
        write_thunk(&mut out[THUNKS + i * THUNK_BYTES..], i, at);
    }
    CODE_BYTES
}

/// Site `i`'s thunk on the page (C's sinit_thunk).
pub fn thunk(i: usize) -> Address {
    STATE.arming.page.get().offset(THUNKS + i * THUNK_BYTES)
}

/// `distance` lies within a rel32's reach with the margin to spare.
fn reaches(distance: i64) -> bool {
    distance >= i64::from(i32::MIN) + REACH_MARGIN && distance <= i64::from(i32::MAX) - REACH_MARGIN
}

/// Every site's call and allocation call reach a page at `page`.
fn page_fits(page: *mut u8) -> bool {
    (0..SITES).all(|i| {
        let s = site(i);
        let d = (page as i64).wrapping_sub(p(s.call) as i64 + 5);
        let e = (page as i64).wrapping_sub(p(s.alloc) as i64 + 5);
        reaches(d) && reaches(e)
    })
}

/// A fresh read-write page every site reaches, searched outward from the image; NULL when none (C's
/// sinit_alloc_near).
pub fn alloc_near() -> Address {
    Address::new(alloc_near_image(p(NEAR_ANCHOR), PAGE_BYTES, page_fits) as usize)
}

/// The page holds exactly the code it must (C's sinit_page_owned; main thread).
pub fn page_owned() -> bool {
    let page = STATE.arming.page.get();
    if page.is_null() {
        return false;
    }
    let want = STATE.tick.want.bytes_mut();
    let n = write_page(want, page.value());
    own_slice(page.as_c(), n) == &want[..n]
}
