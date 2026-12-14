//! Patched bytes as other modules' pins see them: while an entry is ours, reads of it show X4's bytes
//! (fp_patch_view in core/gate.c asks here).
use x4::{Address, image};

use super::c_api;
use super::pins_verify::{ELAPSED_ENTRY, ICON_ENTRY, RELATION_ENTRY};
use super::state::STATE;
use super::types::PATCH_BYTES;

/// The three entries with whether each is ours now and its X4 bytes (C's order: relation, elapsed, icon).
fn entries() -> [(u32, bool, [u8; PATCH_BYTES]); 3] {
    [
        (RELATION_ENTRY, STATE.relation_installed.is_set(), c_api::relation_head::<PATCH_BYTES>()),
        (ELAPSED_ENTRY, STATE.elapsed_installed.is_set(), c_api::elapsed_head::<PATCH_BYTES>()),
        (ICON_ENTRY, STATE.icon_installed.is_set(), c_api::icon_head::<PATCH_BYTES>()),
    ]
}

/// Whether `bytes` bytes from `source` touch an entry that is ours now (pcol_overlaps).
pub fn overlaps(source: Address, bytes: usize) -> bool {
    let base = c_api::image_base();
    if base.is_null()
        || !(STATE.relation_installed.is_set()
            || STATE.elapsed_installed.is_set()
            || STATE.icon_installed.is_set())
    {
        return false;
    }
    entries().into_iter().any(|(rva, on, _)| {
        let entry = image::address_in(base, rva);
        on && source < entry.offset(PATCH_BYTES) && source.offset(bytes) > entry
    })
}

/// X4's bytes into `copy` (a copy of `copy.len()` bytes from `source`) where an entry that is ours lies in it
/// (pcol_unpatch_copy).
pub fn unpatched_write(source: Address, copy: &mut [u8]) {
    let base = c_api::image_base();
    if base.is_null() {
        return;
    }
    let end = source.offset(copy.len());
    for (rva, on, head) in entries() {
        if !on {
            continue;
        }
        for (j, byte) in head.into_iter().enumerate() {
            let at = image::address_in(base, rva).offset(j);
            if at >= source && at < end {
                copy[c_api::index_in(source, at)] = byte;
            }
        }
    }
}
