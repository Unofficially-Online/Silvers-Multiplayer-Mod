//! One pick site's stub: X4's store of the exclude; when it stored nothing and the cell holds the figure, the
//! figure in its place and the descendants flag cleared; back after the store. r9 and the flags are free there.
//! No call, no stack: the stub runs in X4's frame.
use x4::Address;
use x4::data::presentation::proposed;

use super::c_api;
use super::types::{PICK_STUB, STORE_BYTES};

/// The exclude argument's stack offset as an instruction's 8-bit displacement.
const EXCLUDE_DISP: u8 = proposed::CAST_RAY_EXCLUDE_STACK_SLOT as u8;
/// The descendants flag's stack offset as an instruction's 8-bit displacement.
const RELATIVES_DISP: u8 = proposed::CAST_RAY_EXCLUDE_RELATIVES_STACK_SLOT as u8;

/// The form of X4's store at a site: `mov [rsp+0x48],reg` (REX.W, R for r8..r15) inside one 16-byte block
/// (ffig_store_form).
pub fn store_form(at: u32, store: &[u8; STORE_BYTES]) -> bool {
    (at.wrapping_add(4) & !15) == (at & !15)
        && (store[0] & !4) == 0x48
        && store[1] == 0x89
        && (store[2] & 0xc7) == 0x44
        && store[3] == 0x24
        && store[4] == EXCLUDE_DISP
}

/// The stub's bytes in C's order and their count (ffig_stub_write): the counters' and the cell's addresses from C.
pub fn stub_bytes(store: &[u8; STORE_BYTES], back: Address) -> ([u8; PICK_STUB as usize], usize) {
    let mut p = [0u8; PICK_STUB as usize];
    let reg = (store[2] >> 3) & 7;
    let ext = store[0] & 4 != 0;
    let mut n = 0usize;
    let put = |p: &mut [u8; PICK_STUB as usize], n: &mut usize, bytes: &[u8]| {
        p[*n..*n + bytes.len()].copy_from_slice(bytes);
        *n += bytes.len();
    };
    put(&mut p, &mut n, store);
    put(&mut p, &mut n, &[0x48 | if ext { 5 } else { 0 }, 0x85, 0xc0 | (reg << 3) | reg]); // test reg,reg
    put(&mut p, &mut n, &[0x75, 0]); // jnz: X4 excluded something
    let kept = n - 1;
    let kept_from = n;
    put(&mut p, &mut n, &[0x49, 0xb9]);
    put(&mut p, &mut n, &(c_api::pick_cell_address().value() as u64).to_le_bytes()); // mov r9,&cell
    put(&mut p, &mut n, &[0x4d, 0x8b, 0x09]); // mov r9,[r9]
    put(&mut p, &mut n, &[0x4d, 0x85, 0xc9]); // test r9,r9
    put(&mut p, &mut n, &[0x74, 0]); // jz: no figure
    let none = n - 1;
    let none_from = n;
    put(&mut p, &mut n, &[0x4c, 0x89, 0x4c, 0x24, EXCLUDE_DISP]); // mov [rsp+0x48],r9
    put(&mut p, &mut n, &[0xc6, 0x44, 0x24, RELATIVES_DISP, 0x00]); // mov byte [rsp+0x50],0
    put(&mut p, &mut n, &[0x49, 0xb9]);
    put(&mut p, &mut n, &(c_api::pick_named_address().value() as u64).to_le_bytes());
    put(&mut p, &mut n, &[0xf0, 0x49, 0xff, 0x01]); // lock inc qword [r9]
    put(&mut p, &mut n, &c_api::absolute_jump(back));
    p[none] = (n - none_from) as u8;
    put(&mut p, &mut n, &c_api::absolute_jump(back));
    p[kept] = (n - kept_from) as u8;
    put(&mut p, &mut n, &[0x49, 0xb9]);
    put(&mut p, &mut n, &(c_api::pick_kept_address().value() as u64).to_le_bytes());
    put(&mut p, &mut n, &[0xf0, 0x49, 0xff, 0x01]);
    put(&mut p, &mut n, &c_api::absolute_jump(back));
    (p, n)
}
