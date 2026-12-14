//! A member's portable key, reused from the previous walk where it cannot have changed (C: path_det_id_epoch,
//! path_det_saved).
use x4::{Address, Cell};

use super::c_api;
use super::state::STATE;
use super::types::Member;

/// Bump the generation when the identity tables changed (table, count, created generation).
pub fn id_epoch(table: &Cell<Address>, count: &Cell<i64>, created: &Cell<u64>, generation: &Cell<u32>) {
    let now = c_api::world_identity_count();
    let made = c_api::world_identity_generation();
    if table.get() != c_api::world_identities() || count.get() != now || created.get() != made {
        table.set(c_api::world_identities());
        count.set(now);
        created.set(made);
        generation.set(generation.get().wrapping_add(1));
        if generation.get() == 0 {
            generation.set(1);
        }
    }
}

/// The key of a member's runtime ID: the cached one when the same member's key cannot have changed, else a
/// lookup (only the created table after the saved one said no past its seal, with path_det_fast).
#[allow(clippy::too_many_arguments)]
pub fn saved(
    e: &Member,
    generation: u32,
    agent: Address,
    object: Address,
    runtime: u64,
    klass: &mut u32,
    lookups: &Cell<u64>,
    hits: &Cell<u64>,
    sealed_miss: &mut u8,
) -> u64 {
    let same = e.agent == agent && e.object == object && e.runtime == runtime;
    if same
        && (e.generation == generation
            || (u32::from(e.klass) == c_api::KEY_SAVED
                && e.saved != 0
                && c_api::world_identity_sealed() != 0))
    {
        hits.bump();
        *klass = u32::from(e.klass);
        *sealed_miss = e.sealed_miss;
        return e.saved;
    }
    lookups.bump();
    // The saved table said no for this runtime after its seal: it still says no (path_det_fast).
    if same
        && e.sealed_miss != 0
        && STATE.switches.fast.load(x4::Ordering::Relaxed) != 0
        && c_api::world_identity_sealed() != 0
    {
        let found =
            if runtime != 0 && c_api::world_key_portable() != 0 { c_api::created_lookup(runtime) } else { 0 };
        let (mut id, mut k) = if found != 0 { (found, c_api::KEY_CREATED) } else { (0, c_api::KEY_NONE) };
        STATE.keys.created_only.bump();
        if STATE.switches.fast.load(x4::Ordering::Relaxed) == 2 {
            let mut full_klass = 0;
            let full = c_api::world_identity_key(runtime, &mut full_klass);
            STATE.keys.checked.bump();
            if full != id || full_klass != k {
                STATE.keys.mismatches.bump();
                id = full;
                k = full_klass;
            }
        }
        *klass = k;
        *sealed_miss = u8::from(k != c_api::KEY_SAVED);
        return id;
    }
    let sealed = c_api::world_identity_sealed() != 0;
    let id = c_api::world_identity_key(runtime, klass);
    *sealed_miss = u8::from(sealed && *klass != c_api::KEY_SAVED);
    id
}
