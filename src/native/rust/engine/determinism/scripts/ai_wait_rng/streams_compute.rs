//! The script stream of a restored Wait: its script name's hash, saved version, program slot and PC mixed.
use super::c_api::mix;

/// The stream of (script hash, version, slot, pc) (C's ai_wait_stream).
pub fn stream_compute(script: u64, version: u32, slot: u64, pc: u64) -> u64 {
    mix(script ^ mix(u64::from(version) ^ mix(slot ^ mix(pc))))
}
