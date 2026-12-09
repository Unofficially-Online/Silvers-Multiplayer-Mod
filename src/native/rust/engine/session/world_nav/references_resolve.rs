//! The snapshot's runtime references resolved to saved IDs (C: world_nav_resolve).
use x4::data::pathing_state;

use super::types::{BANK_BYTES, PendingState, Resolver, Snapshot};

/// The two runtime IDs a pathing bank references.
pub fn bank_references(bank: &[u8; BANK_BYTES]) -> [u64; 2] {
    let at = pathing_state::REFERENCES;
    let mut first = [0; 8];
    let mut second = [0; 8];
    first.copy_from_slice(&bank[at..at + 8]);
    second.copy_from_slice(&bank[at + 8..at + 16]);
    [u64::from_le_bytes(first), u64::from_le_bytes(second)]
}

/// A runtime ID's saved ID through the resolver; 0 stays 0 without a call.
fn saved_id(resolver: Resolver, runtime: u64) -> u64 {
    if runtime != 0 { resolver.expect("resolver")(runtime) } else { 0 }
}

/// Resolve each pending entry and each bank's two references, in C's order (pending first, per bank).
pub fn references_resolve(snapshot: &mut Snapshot, resolver: Resolver) {
    for p in 0..2 {
        let runtime = snapshot.pending[p][0];
        snapshot.saved[p] = saved_id(resolver, runtime);
        let state = if runtime == 0 {
            PendingState::NULL
        } else if snapshot.saved[p] != 0 {
            PendingState::SAVED
        } else {
            PendingState::UNKNOWN
        };
        snapshot.states[p] = state.value() as u8;
        let references = bank_references(&snapshot.banks[p]);
        for (saved, reference) in snapshot.bank_saved[p].iter_mut().zip(references) {
            *saved = saved_id(resolver, reference);
        }
    }
}
