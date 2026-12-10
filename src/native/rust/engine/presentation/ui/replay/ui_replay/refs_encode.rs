//! A component on the wire: its runtime ID and a check of its portable ID (C's ui_replay/capture.h).
use x4::lockstep;

use super::c_api;
use super::types::REF;

/// The check of `runtime`'s portable ID: its mix with the low bit set, 0 when it has none (C's uirep_check_of).
pub fn check_of(runtime: u64) -> u32 {
    let portable = c_api::portable_of(runtime);
    if portable != 0 { lockstep::mix(portable) as u32 | 1 } else { 0 }
}

/// Write `runtime` and its check, little-endian, into a reference's 12 bytes (C's uirep_put_ref).
pub fn put_ref(out: &mut [u8; REF], runtime: u64) {
    let check = check_of(runtime);
    out[..8].copy_from_slice(&runtime.to_le_bytes());
    out[8..].copy_from_slice(&check.to_le_bytes());
}

/// Read a reference's runtime ID and check (C's uirep_get_ref).
pub fn get_ref(bytes: &[u8; REF]) -> (u64, u32) {
    let mut runtime = [0u8; 8];
    let mut check = [0u8; 4];
    runtime.copy_from_slice(&bytes[..8]);
    check.copy_from_slice(&bytes[8..]);
    (u64::from_le_bytes(runtime), u32::from_le_bytes(check))
}
