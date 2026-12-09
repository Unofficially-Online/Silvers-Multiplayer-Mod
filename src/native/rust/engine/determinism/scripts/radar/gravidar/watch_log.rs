//! The contact watch's rows (diagnostic, native_gate_gravidar_watch): for each keyed apply of a watched saved
//! unit, the sample's sets mapped to portable keys and sorted (C's gravidar_watched, gravidar_watch_map,
//! gravidar_watch_record); Gravidar thread.
use x4::{Ordering, crt, gate};

use super::c_api;
use super::state::STATE;
use super::types::{CONTACT_LIMIT, ContactsCells, SAMPLE_SETS, WATCH_RING, watch_class, world_key};

/// `saved` is one of the watched IDs (C's gravidar_watched).
pub fn watched(saved: u64) -> bool {
    let count = STATE.watch.count.load(Ordering::Relaxed);
    (0..count.max(0) as usize).any(|i| STATE.watch.ids.at(i) == saved)
}

/// C's comparator of (kind, key) pairs: by kind, then by key.
fn pair_compare(a: &[u64; 2], b: &[u64; 2]) -> i32 {
    if a[0] != b[0] {
        return if a[0] < b[0] { -1 } else { 1 };
    }
    if a[1] < b[1] { -1 } else { i32::from(a[1] > b[1]) }
}

/// The set `input` as (kind, key) pairs sorted: a contact's portable key, or its runtime ID marked unmapped
/// (counted); the count of pairs (C's first half of gravidar_watch_map).
fn pairs_of(input: &ContactsCells, pairs: &mut [[u64; 2]; CONTACT_LIMIT]) -> usize {
    let count = (input.count.get() as usize).min(CONTACT_LIMIT);
    for (i, pair) in pairs.iter_mut().enumerate().take(count) {
        let id = input.ids.at(i);
        let mut klass = world_key::NONE;
        let key = c_api::world_identity_key(id, &mut klass);
        if key != 0 {
            pair[0] = if klass == world_key::CREATED { watch_class::CREATED } else { watch_class::SAVED };
            pair[1] = key;
        } else {
            pair[0] = watch_class::UNMAPPED;
            pair[1] = id;
            STATE.watch.unmapped.fetch_add(1, Ordering::SeqCst);
        }
    }
    crt::sort(&mut pairs[..count], pair_compare);
    count
}

/// The ring row at `index` gets set `set` mapped from `input` (C's gravidar_watch_map).
fn set_map(input: &ContactsCells, index: usize, set: usize) {
    let mut pairs = [[0u64; 2]; CONTACT_LIMIT];
    let count = pairs_of(input, &mut pairs);
    let present = input.present.get();
    STATE.watch.ring.with_mut(|ring| {
        let out = &mut ring[index].sets[set];
        out.present = present;
        out.count = count as u32;
        for (i, pair) in pairs.iter().enumerate().take(count) {
            out.klass[i] = pair[0] as u8;
            out.ids[i] = pair[1];
        }
    });
}

/// One row for a keyed apply of watched unit `saved`: its ordinal in this tick, and the scratch sample's sets
/// mapped (cleared when `ok` is false: a failed read, counted) (C's gravidar_watch_record).
pub fn watch_record(saved: u64, ok: bool) {
    let watch = &STATE.watch;
    if gate::tick() != watch.last_tick.get() || saved != watch.last_unit.get() {
        watch.last_ordinal.set(0);
    }
    watch.last_tick.set(gate::tick());
    watch.last_unit.set(saved);
    watch.last_ordinal.bump();
    let cursor = watch.cursor.load(Ordering::SeqCst);
    let index = (cursor as u64 % WATCH_RING as u64) as usize;
    let ordinal = watch.last_ordinal.get();
    watch.ring.with_mut(|ring| {
        let row = &mut ring[index];
        row.tick = gate::tick();
        row.unit = saved;
        row.ordinal = ordinal;
        row.ok = u32::from(ok);
    });
    for set in 0..SAMPLE_SETS {
        if ok {
            set_map(&watch.scratch.contacts[set], index, set);
        } else {
            watch.ring.with_mut(|ring| {
                ring[index].sets[set].present = 0;
                ring[index].sets[set].count = 0;
            });
        }
    }
    if !ok {
        watch.failures.fetch_add(1, Ordering::SeqCst);
    }
    watch.cursor.fetch_add(1, Ordering::SeqCst);
}
