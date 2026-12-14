//! The original-byte view for other modules' pins and read_local (core/gate.c fp_patch_view): our bytes are
//! the rel32 of a site's allocation call (bit 0) or of its constructor call (bit 1, in place); both lie in
//! the site's window, which ends at call+5 and is at most 255 bytes long (C: sinit_patched,
//! sinit_first_near, sinit_overlaps, sinit_unpatch_copy).
use x4::data::image::rva::END;
use x4::data::memory::function::ALLOCATE;
use x4::image::{base, p, rva, rva900};

use super::c_api::site;
use super::state::STATE;
use super::types::SITES;

/// X4's rel32 from the call ending at 9.00 RVA `end` to `target` in the running build (C's X4D).
fn x4_rel(target: u32, end: u32) -> i32 {
    (rva(target) as i64 - rva(end) as i64) as i32
}

/// Site `i`'s call `k` (0 the allocation, 1 the constructor) holds our rel32: its 9.00 RVA and X4's rel32
/// (C's sinit_patched).
fn patched(i: usize, k: u32) -> Option<(u32, i32)> {
    if STATE.arming.installed.at(i) & (1 << k) == 0 {
        return None;
    }
    let s = site(i);
    if k == 0 {
        if s.alloc == 0 {
            return None;
        }
        return Some((s.alloc + 1, x4_rel(ALLOCATE.rva, s.alloc + 5)));
    }
    Some((s.call + 1, x4_rel(s.ctor, s.call + 5)))
}

/// The 9.00 RVA of the running image's address `s` (C's X4R).
fn r(s: usize) -> usize {
    rva900(s.wrapping_sub(base() as usize))
}

/// The first site whose window can reach `s` or later (C's sinit_first_near).
fn first_near(s: usize) -> usize {
    let lo = if s < p(5) as usize { 0 } else { r(s).wrapping_sub(5) as u32 };
    let (mut a, mut b) = (0, SITES);
    while a < b {
        let m = (a + b) / 2;
        if site(m).call < lo {
            a = m + 1;
        } else {
            b = m;
        }
    }
    a
}

/// Our rel32s that lie in `bytes` bytes at `source`, each with X4's original: `each(address, original)` until
/// it answers true; whether one did.
fn any_patched(source: usize, bytes: usize, mut each: impl FnMut(usize, i32) -> bool) -> bool {
    let hi = (r(source).wrapping_add(bytes) as u32).wrapping_add(256);
    let mut i = first_near(source);
    while i < SITES && site(i).call < hi {
        for k in 0..2 {
            let Some((at, original)) = patched(i, k) else {
                continue;
            };
            if each(p(at) as usize, original) {
                return true;
            }
        }
        i += 1;
    }
    false
}

/// `bytes` bytes at `source` cover part of one of our rel32s (C's sinit_overlaps).
pub fn overlaps(source: usize, bytes: usize) -> bool {
    let a = &STATE.arming;
    if !a.armed.is_set() && !a.restored.is_set() {
        return false;
    }
    if source.wrapping_add(bytes) <= base() as usize || source >= p(END) as usize {
        return false;
    }
    any_patched(source, bytes, |at, _| at < source.wrapping_add(bytes) && at + 4 > source)
}

/// X4's original rel32s put into a copy of `copy.len()` bytes read at `source`, where ours lie in it (C's
/// sinit_unpatch_copy).
pub fn unpatch_copy(source: usize, copy: &mut [u8]) {
    let bytes = copy.len();
    if !overlaps(source, bytes) {
        return;
    }
    any_patched(source, bytes, |at, original| {
        for (j, byte) in original.to_le_bytes().iter().enumerate() {
            let byte_at = at + j;
            if byte_at >= source && byte_at < source + bytes {
                copy[byte_at - source] = *byte;
            }
        }
        false
    });
}
