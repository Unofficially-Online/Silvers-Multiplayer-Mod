//! The trampolines' bytes and the bytes a patched site holds (C: pview_abs_jump, pview_mov_rax, pview_write_tramp,
//! pview_rel, pview_patched_bytes). Deterministic: written at the install, compared byte for byte every pass.
use x4::patch::{call_bytes, jump_bytes, rel32};
use x4::{Address, image};

use super::c_api;
use super::types::{CALL, ENGINE, FOV, PATCH, SHIP, TRAMP};

/// Bytes of `jmp [rip+0]` followed by its 8-byte target.
pub const ABSOLUTE_JUMP: usize = 14;
/// Bytes of `mov rax, imm64`.
pub const MOV_RAX: usize = 10;
/// `int3`, what fills the rest of a trampoline.
const INT3: u8 = 0xcc;

/// The FOV site's tail after the stub's address: `call rax; mulss xmm11, xmm0; mulss xmm9, xmm0`.
const FOV_TAIL: [u8; 12] = [0xff, 0xd0, 0xf3, 0x44, 0x0f, 0x59, 0xd8, 0xf3, 0x44, 0x0f, 0x59, 0xc8];
/// The engine site's test: `call rax; test al, al; je +0x0e` (cockpit takes the first jump, the factor; else the
/// second, past it).
const ENGINE_TEST: [u8; 6] = [0xff, 0xd0, 0x84, 0xc0, 0x74, 0x0e];
/// The ship site's first instruction: `mov rbx, rax` keeps the Universe.
const SHIP_SAVE: [u8; 3] = [0x48, 0x8b, 0xd8];
/// The ship site's test: `call rax; test al, al; mov rax, rbx; je +0x0e` (external: the first jump).
const SHIP_TEST: [u8; 9] = [0xff, 0xd0, 0x84, 0xc0, 0x48, 0x8b, 0xc3, 0x74, 0x0e];

/// `jmp [rip+0]` and the 8-byte `target`.
pub fn absolute_jump(target: usize) -> [u8; ABSOLUTE_JUMP] {
    let mut bytes = [0u8; ABSOLUTE_JUMP];
    bytes[..6].copy_from_slice(&[0xff, 0x25, 0, 0, 0, 0]);
    bytes[6..].copy_from_slice(&(target as u64).to_le_bytes());
    bytes
}

/// `mov rax, value`.
pub fn mov_rax(value: usize) -> [u8; MOV_RAX] {
    let mut bytes = [0u8; MOV_RAX];
    bytes[..2].copy_from_slice(&[0x48, 0xb8]);
    bytes[2..].copy_from_slice(&(value as u64).to_le_bytes());
    bytes
}

/// The bytes put one after the other from the start of a trampoline.
struct Writer {
    /// The trampoline, int3 where nothing is written.
    bytes: [u8; TRAMP],
    /// The next byte to write.
    at: usize,
}

impl Writer {
    /// `more` after what is written.
    fn put(&mut self, more: &[u8]) {
        self.bytes[self.at..self.at + more.len()].copy_from_slice(more);
        self.at += more.len();
    }
}

/// X4's code at the 9.00 RVA `rva` in the image the module patches (pnat_base: the image or a test's stand-in).
pub fn x4_at(rva: u32) -> Address {
    image::address_in(c_api::base(), rva)
}

/// The trampoline of site `site`: its stub called with X4's register and stack state, then back to X4's
/// continuation; the call sites' trampolines only jump to the stub, which returns to X4's caller.
pub fn trampoline(site: usize) -> [u8; TRAMP] {
    let mut w = Writer { bytes: [INT3; TRAMP], at: 0 };
    let resume_a = x4_at(c_api::site_resume_a(site)).value();
    match site {
        FOV => {
            w.put(&mov_rax(c_api::stub_address(FOV)));
            w.put(&FOV_TAIL);
            w.put(&absolute_jump(resume_a));
        }
        ENGINE => {
            w.put(&mov_rax(c_api::stub_address(ENGINE)));
            w.put(&ENGINE_TEST);
            w.put(&absolute_jump(resume_a));
            w.put(&absolute_jump(x4_at(c_api::site_resume_b(site)).value()));
        }
        SHIP => {
            w.put(&SHIP_SAVE);
            w.put(&mov_rax(c_api::stub_address(SHIP)));
            w.put(&SHIP_TEST);
            w.put(&absolute_jump(resume_a));
            w.put(&absolute_jump(x4_at(c_api::site_resume_b(site)).value()));
        }
        _ => w.put(&absolute_jump(c_api::stub_address(site))),
    }
    w.bytes
}

/// The bytes site `site` holds while patched: `call` or `jmp` rel32 to its trampoline at `trampoline`.
pub fn patched_bytes(site: usize, trampoline: Address) -> [u8; PATCH] {
    let rel = rel32(x4_at(c_api::site_rva(site)), trampoline);
    if c_api::site_kind(site) == CALL { call_bytes(rel) } else { jump_bytes(rel) }
}
