//! The policy thunks' machine code (C's rc_thunk_bytes) and the state a written site of ours is in (C's
//! rc_site_ours). A thunk is entered by the `call` written over a policy site's 7-byte load (rsp = 8 mod 16): it
//! saves rax..r11, the flags and xmm0..xmm5, calls the pick entry (rc_pick) with the object and the site, and puts the
//! answer into the saved slot of the load's register, so the pops leave only that register changed. The install
//! (C, install.h) writes it on the stub page and checks the page against it.
use x4::Address;

use super::c_api::{pick_entry, policy, site_object, site_prefix};
use super::types::{THUNK_SIZE, object};

/// push rax, rcx, rdx, r8, r9, r10, r11; pushfq; sub rsp, 0x88; movdqu [rsp+0x20..0x70], xmm0..xmm5.
const HEAD: [u8; 55] = [
    0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53, 0x9c, 0x48, 0x81, 0xec, 0x88, 0, 0, 0,
    0xf3, 0x0f, 0x7f, 0x44, 0x24, 0x20, 0xf3, 0x0f, 0x7f, 0x4c, 0x24, 0x30, 0xf3, 0x0f, 0x7f, 0x54, 0x24,
    0x40, 0xf3, 0x0f, 0x7f, 0x5c, 0x24, 0x50, 0xf3, 0x0f, 0x7f, 0x64, 0x24, 0x60, 0xf3, 0x0f, 0x7f, 0x6c,
    0x24, 0x70,
];
/// movdqu xmm0..xmm5, [rsp+0x20..0x70]; add rsp, 0x88; popfq; pop r11, r10, r9, r8, rdx, rcx, rax; ret.
const TAIL: [u8; 56] = [
    0xf3, 0x0f, 0x6f, 0x44, 0x24, 0x20, 0xf3, 0x0f, 0x6f, 0x4c, 0x24, 0x30, 0xf3, 0x0f, 0x6f, 0x54, 0x24,
    0x40, 0xf3, 0x0f, 0x6f, 0x5c, 0x24, 0x50, 0xf3, 0x0f, 0x6f, 0x64, 0x24, 0x60, 0xf3, 0x0f, 0x6f, 0x6c,
    0x24, 0x70, 0x48, 0x81, 0xc4, 0x88, 0, 0, 0, 0x9d, 0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58, 0x5a,
    0x59, 0x58, 0xc3,
];
/// mov rcx, rdi (the object of an RDI site).
const OBJECT_RDI: [u8; 3] = [0x48, 0x89, 0xf9];
/// mov rcx, r12 (the object of an R12 or R12_TRAFFIC site).
const OBJECT_R12: [u8; 3] = [0x4c, 0x89, 0xe1];

/// The saved slot (rsp offset after the thunk's pushes) of the register the site's load writes: ModRM.reg with
/// REX.R from the site's prefix bytes; rax 0xc0, rcx 0xb8, rdx 0xb0, r8 0xa8, 0 for any other register.
fn saved_slot(rex: u8, modrm: u8) -> u32 {
    let reg = u32::from((modrm >> 3) & 7) | if rex & 4 != 0 { 8 } else { 0 };
    match reg {
        0 => 0xc0,
        1 => 0xb8,
        2 => 0xb0,
        8 => 0xa8,
        _ => 0,
    }
}

/// The thunk being made, in its own buffer until it is whole.
struct Thunk {
    /// The bytes so far (the room of one thunk).
    code: [u8; THUNK_SIZE],
    /// How many bytes are made.
    len: usize,
}

impl Thunk {
    /// Appends `bytes`.
    fn put(&mut self, bytes: &[u8]) {
        if let Some(room) = self.code.get_mut(self.len..self.len + bytes.len()) {
            room.copy_from_slice(bytes);
        }
        self.len += bytes.len();
    }
}

/// Writes site `site`'s thunk at `out` (its first bytes only: the rest of the room is left as it is) and answers
/// its length; 0, writing nothing, for a site without an object or whose load writes a register with no slot.
pub fn thunk_bytes(site: u32, out: Address) -> u32 {
    let kind = site_object(site);
    let slot = saved_slot(site_prefix(site, 0), site_prefix(site, 2));
    if slot == 0 || kind == object::NONE {
        return 0;
    }
    let mut thunk = Thunk { code: [0; THUNK_SIZE], len: 0 };
    thunk.put(&HEAD);
    thunk.put(if kind == object::RDI { &OBJECT_RDI } else { &OBJECT_R12 });
    thunk.put(&[0xba]); // mov edx, site
    thunk.put(&site.to_le_bytes());
    thunk.put(&[0x48, 0xb8]); // mov rax, rc_pick
    thunk.put(&(pick_entry().value() as u64).to_le_bytes());
    thunk.put(&[0xff, 0xd0]); // call rax
    thunk.put(&[0x48, 0x89, 0x84, 0x24]); // mov [rsp+slot], rax
    thunk.put(&slot.to_le_bytes());
    thunk.put(&TAIL);
    for (i, &byte) in thunk.code.iter().take(thunk.len).enumerate() {
        out.offset(i).store_plain(byte);
    }
    thunk.len as u32
}

/// The state a written site of ours must be in: 2 (the thunk form) under the policy for a site with an object,
/// else 1 (the page slot).
pub fn site_ours(site: u32) -> i32 {
    if policy() != 0 && site_object(site) != object::NONE { 2 } else { 1 }
}
