//! The notes: what the Gravidar thread records right after one keyed unit apply.
use core::sync::atomic::Ordering;

use x4::data::{active_gravidar_unit, gravidar_scan_entry};
use x4::{Address, gate, os};

use super::c_api;
use super::entries_read::{Walk, walk};
use super::keys_resolve::key;
use super::scanner_read::{home, key_edges, no_scanner, read_scanner, set_home};
use super::sets_read::{has, read_set, sort};
use super::state::{FOUND, Item, KEY_NONE, LIST, NO_ROW, PROBE, PostRow, STATE, count};

/// Domain of the digest's seed.
const DIGEST_DOMAIN: u64 = 0x5834_4c47_5053_5453;

/// Pushes a row into the ring, up to the per-tick limit.
fn push(r: &PostRow) {
    if STATE.tick.get() != r.tick {
        STATE.tick.set(r.tick);
        STATE.tick_rows.set(0);
    }
    STATE.tick_rows.set(STATE.tick_rows.get().wrapping_add(1));
    if STATE.tick_rows.get() > super::state::TICK_ROWS {
        count(&STATE.dropped);
    } else {
        let index = STATE.rows.load(Ordering::SeqCst);
        STATE.ring.set_at((index as u64 % super::state::RING as u64) as usize, *r);
        STATE.rows.swap(index + 1, Ordering::SeqCst);
    }
}

/// The merge of two sorted sets, at (i, j): the next contact is added (only in the new set) or removed.
fn merge_step(new_set: &[u64], old_set: &[u64], now: usize, old: usize, i: usize, j: usize) -> (bool, bool) {
    let add = j == old || (i < now && new_set[i] < old_set[j]);
    let rem = i == now || (j < old && old_set[j] < new_set[i]);
    (add, rem)
}

/// Reads both sets (the unit's contacts, then the scan entry's) into the work buffers; None when either is
/// unreadable.
fn read_sets(
    unit: Address,
    result: Address,
    new_set: &mut [u64],
    old_set: &mut [u64],
) -> Option<(usize, usize)> {
    let now = read_set(unit.offset(active_gravidar_unit::CONTACTS), new_set)?;
    let old = read_set(result.offset(gravidar_scan_entry::CONTACTS), old_set)?;
    Some((now, old))
}

/// Probe: every apply of the probe's unit gives a row, posted or not.
pub fn probe_note(unit: Address, result: Address, saved: u64, klass: u32) {
    if STATE.busy.swap(1, Ordering::SeqCst) != 0 {
        count(&STATE.failures);
        return;
    }
    let error = os::last_error();
    probe_row(unit, result, saved, klass);
    STATE.busy.swap(0, Ordering::SeqCst);
    os::set_last_error(error);
}

/// The probe's row for one apply of its unit, with the note's guard already held.
fn probe_row(unit: Address, result: Address, saved: u64, klass: u32) {
    STATE.probe_row.with_mut(|rows| {
        STATE.probe_own.with_mut(|own| {
            STATE.new_set.with_mut(|new_set| {
                STATE.old_set.with_mut(|old_set| {
                    probe_body(unit, result, saved, klass, (&mut rows[0], own, new_set, old_set))
                });
            });
        });
    });
}

/// The probe's row built over the two work buffers.
fn probe_body(
    unit: Address,
    result: Address,
    saved: u64,
    klass: u32,
    work: (&mut PostRow, &mut [u8], &mut [u64], &mut [u64]),
) {
    let (r, own, new_set, old_set) = work;
    // The contact as a saved ID or, with the created bit, the created ID of an object made after the load.
    if STATE.probe_runtime.get() == 0 {
        let contact = STATE.probe_contact.get();
        let runtime = if contact >> 63 != 0 {
            c_api::created_runtime_of(contact)
        } else {
            c_api::pilot_reverse(contact)
        };
        STATE.probe_runtime.set(runtime);
    }
    let Some((now, old)) = read_sets(unit, result, new_set, old_set) else {
        count(&STATE.failures);
        return;
    };
    let Some(scan) = unit.offset(active_gravidar_unit::LAST_SCAN_TIME).read::<f64>() else {
        count(&STATE.failures);
        return;
    };
    sort(new_set, now);
    sort(old_set, old);
    *r = NO_ROW;
    r.tick = gate::tick();
    r.unit = saved;
    r.unit_klass = klass as u8;
    r.now = now as u32;
    r.old = old as u32;
    r.time = scan.to_bits();
    r.state |= PROBE;
    let scanner = read_scanner(result, r, own);
    let a = scanner.unwrap_or_else(no_scanner);
    let runtime = STATE.probe_runtime.get();
    if runtime != 0 {
        let item = key(runtime);
        if has(new_set, now, runtime) {
            r.plus[0] = item;
            r.added = 1;
        } else {
            r.minus[0] = item;
            r.removed = 1;
        }
    }
    if let Some((groups, group, wide)) = home(scanner.is_some(), result) {
        set_home(r, groups, group, wide);
        let set = Walk { now, old, new_set, old_set };
        STATE.chunk.with_mut(|chunk| walk(r, groups, &a, &set, chunk));
        key_edges(r);
    }
    push(r);
}

/// Gravidar thread, right after one keyed apply of the unit with portable key `saved`; `result` is its scan entry.
pub fn note(unit: Address, result: Address, saved: u64, klass: u32) {
    if STATE.active.load(Ordering::SeqCst) == 0 || unit.is_null() || result.is_null() {
        return;
    }
    if STATE.probe_unit.get() != 0 && saved == STATE.probe_unit.get() {
        probe_note(unit, result, saved, klass);
    }
    let Some(scan) = unit.offset(active_gravidar_unit::LAST_SCAN_TIME).read::<f64>() else {
        count(&STATE.failures);
        return;
    };
    let Some(event) = unit.offset(active_gravidar_unit::LAST_SCANNED_EVENT_TIME).read::<f64>() else {
        count(&STATE.failures);
        return;
    };
    if scan != event || scan < 0.0 || scan.is_nan() {
        return; // no post in this apply
    }
    if STATE.busy.swap(1, Ordering::SeqCst) != 0 {
        count(&STATE.failures);
        return;
    }
    let error = os::last_error();
    post_row(unit, result, saved, klass, scan);
    STATE.busy.swap(0, Ordering::SeqCst);
    os::set_last_error(error);
}

/// The row of one posted change, with the note's guard already held.
fn post_row(unit: Address, result: Address, saved: u64, klass: u32, scan: f64) {
    STATE.post_row.with_mut(|rows| {
        STATE.post_own.with_mut(|own| {
            STATE.new_set.with_mut(|new_set| {
                STATE.old_set.with_mut(|old_set| {
                    post_body(unit, result, saved, klass, scan, (&mut rows[0], own, new_set, old_set))
                });
            });
        });
    });
}

/// The post's row built over the two work buffers.
fn post_body(
    unit: Address,
    result: Address,
    saved: u64,
    klass: u32,
    scan: f64,
    work: (&mut PostRow, &mut [u8], &mut [u64], &mut [u64]),
) {
    let (r, own, new_set, old_set) = work;
    count(&STATE.posts);
    let Some((now, old)) = read_sets(unit, result, new_set, old_set) else {
        count(&STATE.failures);
        return;
    };
    sort(new_set, now);
    sort(old_set, old);
    let (mut added, mut removed) = (0u32, 0u32);
    let (mut i, mut j) = (0usize, 0usize);
    while i < now || j < old {
        let (add, rem) = merge_step(new_set, old_set, now, old, i, j);
        if !add && !rem {
            i += 1;
            j += 1;
            continue;
        }
        if add {
            added += 1;
            i += 1;
        } else {
            removed += 1;
            j += 1;
        }
    }
    if added == 0 && removed == 0 {
        count(&STATE.timers);
        return;
    }
    *r = NO_ROW;
    r.tick = gate::tick();
    r.unit = saved;
    r.unit_klass = klass as u8;
    r.now = now as u32;
    r.old = old as u32;
    r.time = scan.to_bits();
    // The scanning unit: its own scan entry, and its group in the sector.
    let scanner = read_scanner(result, r, own);
    let a = scanner.unwrap_or_else(no_scanner);
    let home = home(scanner.is_some(), result);
    match home {
        Some((groups, group, wide)) => set_home(r, groups, group, wide),
        None => count(&STATE.homeless),
    }
    let hash = list_changes(r, new_set, old_set, now, old);
    if let Some((groups, _, _)) = home {
        let set = Walk { now, old, new_set, old_set };
        STATE.chunk.with_mut(|chunk| walk(r, groups, &a, &set, chunk));
        key_edges(r);
    }
    count_absent(r);
    count(&STATE.changes);
    let seed = c_api::lockstep_seed(DIGEST_DOMAIN, r.tick, saved, hash, u64::from(klass), 0);
    STATE.digest.set(STATE.digest.get().wrapping_add(c_api::lockstep_mix(seed)));
    push(r);
}

/// The added and removed contacts into the row's lists; the digest of the keyed ones.
fn list_changes(r: &mut PostRow, new_set: &[u64], old_set: &[u64], now: usize, old: usize) -> u64 {
    let mut hash = 0u64;
    let (mut i, mut j) = (0usize, 0usize);
    while i < now || j < old {
        let (add, rem) = merge_step(new_set, old_set, now, old, i, j);
        if !add && !rem {
            i += 1;
            j += 1;
            continue;
        }
        let item: Item = key(if add { new_set[i] } else { old_set[j] });
        if item.klass != KEY_NONE {
            hash = hash.wrapping_add(c_api::lockstep_mix(
                item.key ^ (u64::from(add) << 63) ^ (u64::from(item.klass) << 62),
            ));
        }
        if add {
            if (r.added as usize) < LIST {
                r.plus[r.added as usize] = item;
            }
            r.added += 1;
            i += 1;
        } else {
            if (r.removed as usize) < LIST {
                r.minus[r.removed as usize] = item;
            }
            r.removed += 1;
            j += 1;
        }
    }
    hash
}

/// Listed contacts the walk did not find.
fn count_absent(r: &PostRow) {
    for item in r.plus.iter().take((r.added as usize).min(LIST)) {
        if item.state & FOUND == 0 {
            count(&STATE.absent);
        }
    }
    for item in r.minus.iter().take((r.removed as usize).min(LIST)) {
        if item.state & FOUND == 0 {
            count(&STATE.absent);
        }
    }
}
