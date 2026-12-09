//! The tick's sums and the pass rows: a pass is a changed due time of a field still at the same index.
use x4::{Address, Ordering};

use super::c_api;
use super::fields_walk::fields;
use super::state::STATE;
use super::types::{FIELD_CAP, Field, PassRow, RING, Tally, UNKNOWN_DRAWS};

/// Change this tick's tally in place (UI thread only).
pub fn now_update(update: impl FnOnce(&mut Tally)) {
    let mut now = STATE.now.get();
    update(&mut now);
    STATE.now.set(now);
}

/// A new tick's tally; the finished one becomes the last (C's region_rng_roll).
pub fn roll(tick: u64) {
    let now = STATE.now.get();
    if now.open != 0 && now.tick == tick {
        return;
    }
    if now.open != 0 {
        STATE.last.set(now);
    }
    STATE.now.set(Tally { tick, open: 1, ..Tally::ZERO });
}

/// What one scoped Move did, for `record`.
pub struct Move<'a> {
    /// The region.
    pub object: Address,
    /// Its DamageFields before the Move.
    pub before: &'a [Field],
    /// The tick.
    pub tick: u64,
    /// The region's saved ID (0: none).
    pub saved: u64,
    /// The Move's ordinal in the tick.
    pub ordinal: u64,
    /// The keyed word (0 without a saved ID).
    pub key: u64,
    /// The word the Move started on.
    pub word: u64,
    /// The word it left.
    pub exit: u64,
    /// It ran on the keyed word.
    pub seeded: bool,
}

/// The Move's draws into the sums, and a row per pass (C's region_rng_record).
pub fn record(scope: &Move<'_>) {
    let draws = if scope.exit == scope.word { 0 } else { c_api::steps(scope.word, scope.exit) };
    if draws == UNKNOWN_DRAWS {
        STATE.counts.draws_unknown.fetch_add(1, Ordering::SeqCst);
    } else {
        STATE.draws.set(STATE.draws.get().wrapping_add(u64::from(draws)));
        now_update(|now| now.draws = now.draws.wrapping_add(u64::from(draws)));
    }
    if scope.before.is_empty() {
        return;
    }
    let mut after = [Field::ZERO; FIELD_CAP];
    let mut now_count = 0u32;
    if !fields(scope.object, &mut after, &mut now_count, false) {
        STATE.counts.failures.fetch_add(1, Ordering::SeqCst);
        return;
    }
    for before in scope.before {
        let found =
            after[..now_count as usize].iter().find(|a| a.field == before.field && a.index == before.index);
        let Some(after) = found else {
            continue;
        };
        if after.due == before.due {
            continue;
        }
        STATE.counts.passes.fetch_add(1, Ordering::SeqCst);
        let mix = c_api::lockstep_mix;
        let pass_mix =
            mix(scope.saved ^ mix((u64::from(after.index) << 32) ^ mix(after.due ^ mix(after.last))));
        now_update(|now| {
            now.passes += 1;
            now.dueset = now.dueset.wrapping_add(pass_mix);
        });
        let index = STATE.counts.cursor.fetch_add(1, Ordering::SeqCst);
        STATE.ring.set_at(
            (index as u64 % RING as u64) as usize,
            PassRow {
                tick: scope.tick,
                region: scope.saved,
                ordinal: scope.ordinal,
                key: scope.key,
                word: scope.word,
                exit: scope.exit,
                last: after.last,
                due: after.due,
                prior: before.due,
                draws,
                field: after.index,
                seeded: u8::from(scope.seeded),
                mapped: u8::from(scope.saved != 0),
                pad: [0; 6],
            },
        );
    }
}
