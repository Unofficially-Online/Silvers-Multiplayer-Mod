//! A place's stub, as bytes: the replayed instructions, the volatile registers saved, the two bodies moved into
//! rcx and rdx, the place's index in r8d, the call of the order's helper, the carry set from its answer, the
//! replayed instructions after it, a branch place's jae, the jump back (C: corient_mov, corient_write_stub).
use x4::Address;
use x4::image::b;

use super::types::{INT3, JUMP_OPCODE, RCX, RDX, RESTORE, SAVE, STUB, Site};

/// The stub being written, at its own run address.
struct Writer<'a> {
    /// The stub's bytes.
    out: &'a mut [u8; STUB],
    /// The next byte.
    at: usize,
}

impl Writer<'_> {
    /// `bytes` appended; false when they do not fit (the C writes them and refuses at the end).
    fn put(&mut self, bytes: &[u8]) -> bool {
        let end = self.at + bytes.len();
        if end > STUB {
            return false;
        }
        self.out[self.at..end].copy_from_slice(bytes);
        self.at = end;
        true
    }

    /// `mov dst, src` (64-bit) appended; nothing when they are the same register (C's corient_mov).
    fn mov(&mut self, dst: u8, src: u8) -> bool {
        if dst == src {
            return true;
        }
        let rex = 0x48 | if dst >= 8 { 4 } else { 0 } | if src >= 8 { 1 } else { 0 };
        self.put(&[rex, 0x8b, 0xc0 | ((dst & 7) << 3) | (src & 7)])
    }

    /// The rel32 from the end of an instruction of `length` bytes starting here (run at `run`) to `target`; None
    /// out of reach.
    fn rel_to(&self, run: Address, length: usize, target: Address) -> Option<i32> {
        let end = (run.value() as i64).wrapping_add((self.at + length) as i64);
        i32::try_from((target.value() as i64).wrapping_sub(end)).ok()
    }
}

/// Place `site`'s stub (index `index`) into `out`, run at `run`, targets in the image at `base`, helper at
/// `helper`; its length, 0 when it does not fit, a target is out of reach or the registers cannot be moved.
pub fn write_stub(
    out: &mut [u8; STUB],
    run: Address,
    site: &Site,
    index: u32,
    base: Address,
    helper: usize,
) -> usize {
    let (pre_n, post_n) = (site.pre_n as usize, site.post_n as usize);
    if (site.x == RDX && site.y == RCX) || pre_n > site.pre.len() || post_n > site.post.len() {
        return 0;
    }
    out.fill(INT3);
    let mut w = Writer { out, at: 0 };
    let mut ok = w.put(&site.pre[..pre_n]) && w.put(&SAVE);
    ok = ok
        && if site.x == RDX {
            w.mov(RCX, site.x) && w.mov(RDX, site.y)
        } else {
            w.mov(RDX, site.y) && w.mov(RCX, site.x)
        };
    // mov r8d, index; mov rax, helper; call rax
    ok = ok && w.put(&[0x41, 0xb8]) && w.put(&index.to_le_bytes());
    ok = ok && w.put(&[0x48, 0xb8]) && w.put(&(helper as u64).to_le_bytes()) && w.put(&[0xff, 0xd0]);
    ok = ok && w.put(&RESTORE) && w.put(&site.post[..post_n]);
    if !ok {
        return 0;
    }
    if site.taken != 0 {
        // jae taken
        let Some(r) = w.rel_to(run, 6, Address::new(b(base.as_c(), site.taken) as usize)) else {
            return 0;
        };
        if !(w.put(&[0x0f, 0x83]) && w.put(&r.to_le_bytes())) {
            return 0;
        }
    }
    // jmp resume
    let Some(r) = w.rel_to(run, 5, Address::new(b(base.as_c(), site.resume) as usize)) else {
        return 0;
    };
    if !(w.put(&[JUMP_OPCODE]) && w.put(&r.to_le_bytes())) {
        return 0;
    }
    w.at
}
