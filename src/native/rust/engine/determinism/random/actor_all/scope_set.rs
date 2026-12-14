//! One keyed scope: the caller's word saved and the key put in; at the close the word put back and the scope's
//! draws counted into this thread's shard (C's actor_all_open / actor_all_close).
use x4::c::Word;
use x4::{Ordering, gate, os};

use super::c_api;
use super::state::STATE;
use super::steps_count::steps_count;
use super::tallies_count::{shard_here, tally_add};
use super::types::{DRAWS_SPREAD, ROW_RING, Shard, UNKNOWN_DRAWS, field};

/// An open scope (C's actor_all_scope).
pub struct Scope {
    /// This thread's shard.
    shard: &'static Shard,
    /// The caller's word, put back at the close.
    saved: u64,
    /// The key the scope started from.
    seed: u64,
    /// Time stamp at the call's start (timed calls).
    t0: u64,
    /// Time stamp after the open (timed calls).
    t1: u64,
    /// The actor's portable ID.
    id: u64,
    /// The scope's path.
    path: usize,
    /// This call is timed.
    timed: bool,
    /// The actor is a created one.
    created: bool,
}

/// The scope's key: the path's domain with (tick, ID, stream, ordinal, detail).
pub fn key_compute(path: usize, tick: u64, id: u64, stream: u64, ordinal: u64, detail: u64) -> u64 {
    c_api::lockstep_seed(STATE.domains.get()[path], tick, id, stream, ordinal, detail)
}

/// Open a scope: the caller's word saved, `key` written in.
#[allow(clippy::too_many_arguments)]
pub fn scope_open(
    path: usize,
    rng: Word<u64>,
    key: u64,
    id: u64,
    key_class: u32,
    t0: u64,
    timed: bool,
) -> Scope {
    let shard = shard_here();
    let created = key_class == c_api::world_key_created();
    let saved = rng.get();
    rng.set(key);
    let t1 = if timed { os::timestamp_counter() } else { 0 };
    Scope { shard, saved, seed: key, t0, t1, id, path, timed, created }
}

/// Close a scope: the caller's word back, then the scope's tallies (and a row when rows are kept).
pub fn scope_close(scope: &Scope, rng: Word<u64>) {
    let t2 = if scope.timed { os::timestamp_counter() } else { 0 };
    let exit = rng.get();
    rng.set(scope.saved);
    let draws = steps_count(scope.seed, exit);
    let (s, p) = (scope.shard, scope.path);
    tally_add(s, p, field::KEYED, 1);
    if scope.created {
        tally_add(s, p, field::CREATED, 1);
    }
    if draws == UNKNOWN_DRAWS {
        tally_add(s, p, field::UNKNOWN, 1);
    } else if draws != 0 {
        tally_add(s, p, field::DRAWN, 1);
        tally_add(s, p, field::DRAWS, u64::from(draws));
    }
    if draws != 0 && STATE.rows_armed.load(Ordering::SeqCst) != 0 {
        let index = STATE.rows.fetch_add(1, Ordering::SeqCst);
        let row = &STATE.ring[(index as u64 % ROW_RING as u64) as usize];
        row.tick.set(gate::tick());
        row.id.set(scope.id);
        row.path.set(p as u32);
        row.draws.set(draws);
    }
    tally_add(s, p, field::KEYSET, c_api::lockstep_mix(scope.seed));
    tally_add(
        s,
        p,
        field::DRAWSET,
        c_api::lockstep_mix(scope.seed ^ u64::from(draws).wrapping_mul(DRAWS_SPREAD)),
    );
    if scope.timed {
        let t3 = os::timestamp_counter();
        tally_add(s, p, field::TIMED, 1);
        tally_add(s, p, field::TICKS, scope.t1.wrapping_sub(scope.t0).wrapping_add(t3.wrapping_sub(t2)));
    }
}
