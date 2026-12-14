//! The gate's copy helpers: other modules' pins and guarded reads see X4's bytes where ours are at the three sites
//! (C's gshadow_overlaps and gshadow_unpatch_copy, called by core/gate.c's hash_ok and read_local).
use x4::{Address, Ordering};

use super::sites_compute::{create_bytes, entry_bytes, read_bytes};
use super::state::STATE;

/// [start, start + len) and [s, s + bytes) share a byte.
fn shares(start: Address, len: usize, s: usize, bytes: usize) -> bool {
    start.value() < s.wrapping_add(bytes) && start.value().wrapping_add(len) > s
}

/// The copied range [source, source + bytes) covers a byte of a site while ours may be there (C's
/// gshadow_overlaps).
pub fn overlaps(source: Address, bytes: usize) -> bool {
    if STATE.patched.load(Ordering::Relaxed) == 0 || source.is_null() || bytes == 0 {
        return false;
    }
    let s = source.value();
    shares(STATE.read_at.get().offset(1), 4, s, bytes)
        || shares(STATE.create_at.get(), 8, s, bytes)
        || shares(STATE.entry_at.get(), 5, s, bytes)
}

/// X4's bytes of `site` put over the bytes of `copy` that hold it.
fn site_restore(site: Address, original: &[u8], source: usize, copy: &mut [u8]) {
    for (j, byte) in original.iter().enumerate() {
        let p = site.value().wrapping_add(j);
        if p >= source && p < source.wrapping_add(copy.len()) {
            copy[p - source] = *byte;
        }
    }
}

/// `copy` (read from `source`) with X4's bytes where ours sit (C's gshadow_unpatch_copy).
pub fn unpatch_copy(source: Address, copy: &mut [u8]) {
    if !overlaps(source, copy.len()) {
        return;
    }
    let (r, c, e) = (read_bytes(false), create_bytes(false), entry_bytes(false));
    let s = source.value();
    site_restore(STATE.read_at.get().offset(1), &r, s, copy);
    site_restore(STATE.create_at.get(), &c, s, copy);
    site_restore(STATE.entry_at.get(), &e, s, copy);
}
