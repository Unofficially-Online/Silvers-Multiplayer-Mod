//! The pick (C's po_pick): X4's logic, the draws from X4's generator, the walk in the order the mode asks for.
use core::sync::atomic::Ordering;

use x4::data::{selection_table, selection_table_node};
use x4::{Address, CText};

use super::c_api::{draw, next_node};
use super::rows_write::{ring_in_window, write_note};
use super::state::STATE;
use super::tables_read::{read_pool, read_tree};
use super::types::{MAX, Mode, PICK_WEIGHTED, PICK_WEIGHTED_TWICE};
use super::walks_find::{find_position, find_walked, find_walked_in_map};

/// A failure: the stage names it, the gate's check stops the session at its turn.
fn fail(why: CText) {
    STATE.stage.set(why);
    STATE.failures.fetch_add(1, Ordering::SeqCst);
}

/// The record an entry holds (what X4's pick returns).
fn record_of(node: Address) -> u64 {
    node.offset(selection_table_node::proposed::RECORD).load_plain::<u64>()
}

/// Passes of weighted draws for the table's mode: 2 for mode 4, 1 for mode 3, none for modes 0-2.
fn passes(mode: i32) -> u32 {
    match mode {
        PICK_WEIGHTED_TWICE => 2,
        PICK_WEIGHTED => 1,
        _ => 0,
    }
}

/// One draw below the total weight from X4's generator; the total itself when it is 1 or less.
fn draw_below(target: u32, total: i32, state: Address) -> i32 {
    if total > 1 { draw(target, total, state) as i32 } else { total }
}

/// A table of fewer than two entries: the draws are all that matters; its only entry's record, or 0.
fn apply_small(target: u32, map: Address, state: Address, mode: i32, total: i32, size: u64) -> u64 {
    STATE.small.bump();
    let only =
        if size != 0 { map.offset(selection_table::FIRST).load_plain::<Address>() } else { Address::NULL };
    for _ in 0..passes(mode) {
        let r = draw_below(target, total, state);
        if !only.is_null() && find_walked(&[only], r).is_some() {
            return record_of(only);
        }
    }
    if only.is_null() { 0 } else { record_of(only) }
}

/// A table too large to hold: X4's walk over its map, unrecorded; the first key when the draws run out.
fn apply_unheld(target: u32, map: Address, state: Address, mode: i32, total: i32) -> u64 {
    for _ in 0..passes(mode) {
        let r = draw_below(target, total, state);
        let first = map.offset(selection_table::FIRST).load_plain::<Address>();
        if let Some(node) = find_walked_in_map(map, first, r, next_node) {
            return record_of(node);
        }
    }
    record_of(map.offset(selection_table::FIRST).load_plain::<Address>())
}

/// Pick `target` (one of X4's four copies) from table `map`, called from `caller` (the call's RVA, 0 unknown), with
/// X4's generator state (NULL for the plain copies): the record of the entry the walk in the mode's order lands on.
pub fn apply_pick(target: u32, caller: u32, map: Address, state: Address) -> u64 {
    let mode = map.offset(selection_table::MODE).load_plain::<i32>();
    let total = map.offset(selection_table::TOTAL).load_plain::<i32>();
    let size = map.offset(selection_table::SIZE).load_plain::<u64>();
    STATE.picks.bump();
    if size < 2 {
        return apply_small(target, map, state, mode, total, size);
    }
    let mut pool = [Address::NULL; MAX];
    let mut tree = [Address::NULL; MAX];
    let pooled = read_pool(map, &mut pool);
    let treed = read_tree(map, &mut tree);
    let mut canonical = STATE.mode.get() == Mode::CANONICAL;
    if pooled.is_none() || treed.is_none() {
        if canonical {
            fail(if treed.is_none() { CText::of(c"nodes") } else { CText::of(c"pool") });
        }
        canonical = false;
    }
    let Some(treed) = treed else {
        return apply_unheld(target, map, state, mode, total);
    };
    if treed == 0 {
        return 0;
    }
    let pool = pooled.map(|count| &pool[..count]);
    let tree = &tree[..treed];
    let mut native = None;
    let mut canon = None;
    let mut last_draw = 0u32;
    for _ in 0..passes(mode) {
        let r = draw_below(target, total, state);
        last_draw = r as u32;
        let a = find_walked(tree, r);
        let b = pool.and_then(|pool| find_walked(pool, r));
        native = a;
        canon = b;
        // Keep going only if the order in use ran out.
        if if canonical { b.is_some() } else { a.is_some() } {
            break;
        }
    }
    let native = native.unwrap_or(tree[0]);
    if canon.is_none()
        && let Some(pool) = pool
        && !pool.is_empty()
    {
        canon = Some(pool[0]);
    }
    let picked = if canonical { canon.unwrap_or(Address::NULL) } else { native };
    if let Some(pool) = pool {
        let a = find_position(pool, native);
        let b = canon.map_or(-1, |canon| find_position(pool, canon));
        if a != b {
            STATE.moved.bump();
        }
        if let Some(ring) = ring_in_window() {
            write_note(&ring, target, caller, map, mode, total, last_draw, a, b);
        }
    }
    record_of(picked)
}
