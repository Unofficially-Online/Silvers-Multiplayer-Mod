//! The saver's identity and gone-row capture: every saved identity and every live created object (sorted by
//! runtime ID, each once) into IDS; the census rows of objects gone at T into GONE. And what a joiner's first
//! census capture asks of the package: the created rows the session held (IDS pad 1) and the gone rows.
use x4::Address;
use x4::crt::CBlock;

use super::c_api::{
    Gate, KEY_CREATED, KEY_SAVED, TablesOut, census_item, census_ready, census_rows, created_captured,
    created_count, created_generation, created_id, created_listed, created_lock_shared, created_runtime,
    created_unlock_shared, identities_capacity, identities_present, identity_runtime, identity_saved,
    ids_count, rx_gone_count, rx_gone_first, rx_id_klass, rx_id_pad, rx_id_portable, rx_ids_table, rx_loaded,
    rx_version,
};
use super::state::STATE;
use super::types::{GoneRecord, IdRecord};

/// The package version from which IDS pad 1 and GONE exist.
const VERSION_ROWS: u32 = 13;

/// IDS pad 1: the session's census held the created object's row.
const PAD_ROW_HELD: u32 = 1;

/// The census item's saved key's top bit: a created object's row.
const SAVED_CREATED_BIT: u32 = 63;

/// C's join_id_cmp: by runtime ID.
fn id_order(x: &IdRecord, y: &IdRecord) -> i32 {
    if x.runtime < y.runtime { -1 } else { i32::from(x.runtime > y.runtime) }
}

/// C's join_gone_cmp: by portable key.
fn gone_order(x: &GoneRecord, y: &GoneRecord) -> i32 {
    if x.portable < y.portable { -1 } else { i32::from(x.portable > y.portable) }
}

/// C's join_capture_ids: the saved identities and (under created_lock, shared) the live created objects into t's
/// IDS records, sorted; false when memory runs out or a runtime ID comes twice.
pub fn capture_ids(t: TablesOut) -> bool {
    let mut cap: u32 = 0;
    if identities_present() {
        for i in 0..identities_capacity() {
            let runtime = identity_runtime(i);
            if runtime == 0 {
                continue;
            }
            let r = IdRecord { runtime, portable: identity_saved(i), klass: KEY_SAVED, pad: 0 };
            if !t.ids_push(&mut cap, &r) {
                return false;
            }
        }
    }
    if created_listed() {
        created_lock_shared();
        let mut ok = true;
        let count = created_count();
        let mut i = 0;
        while i < count && ok {
            let pad = if created_captured(i) { PAD_ROW_HELD } else { 0 };
            let r =
                IdRecord { runtime: created_runtime(i), portable: created_id(i), klass: KEY_CREATED, pad };
            ok = t.ids_push(&mut cap, &r);
            i += 1;
        }
        t.gate_created_live_set(count);
        created_unlock_shared();
        if !ok {
            return false;
        }
    }
    let unique = t.ids_with(|records| {
        x4::crt::sort(records, id_order);
        (1..records.len()).all(|i| records[i].runtime != records[i - 1].runtime)
    });
    if !unique {
        return false;
    }
    t.gate_identities_set(t.ids_count(), created_generation());
    true
}

/// C's join_capture_gone: every census row (created ones only when `in_map` misses their object) into t's GONE
/// records, sorted; false when memory runs out or a key is 0 or twice. No census or no map: true.
pub fn capture_gone(t: TablesOut, has_map: bool, in_map: impl Fn(u64) -> bool) -> bool {
    if !census_ready() || !has_map {
        return true;
    }
    let mut cap: u32 = 0;
    for i in 0..census_rows() {
        let (saved, runtime) = census_item(i);
        if (saved >> SAVED_CREATED_BIT) != 0 && runtime != 0 && in_map(runtime) {
            continue;
        }
        if !t.gone_push(&mut cap, &GoneRecord { portable: saved }) {
            return false;
        }
    }
    t.gone_with(|records| {
        x4::crt::sort(records, gone_order);
        (0..records.len())
            .all(|i| records[i].portable != 0 && (i == 0 || records[i - 1].portable != records[i].portable))
    })
}

/// C's join_row_keys: the created rows the session's census held at T (IDS pad 1) as portable keys (built once per
/// package; C's malloc block); their count, 0 without a loaded package of version 13 or its IDS.
pub fn row_keys() -> (Option<CBlock<u64>>, u32, bool) {
    if rx_loaded() == 0 || rx_version() < VERSION_ROWS || rx_ids_table().is_null() {
        return (None, 0, false);
    }
    let table = rx_ids_table();
    let count = ids_count();
    if STATE.row_from.get() != table || STATE.row_from_n.get() != count {
        if let Some(old) = STATE.rows.get() {
            old.free();
        }
        STATE.rows.set(None);
        STATE.row_count.set(0);
        STATE.row_from.set(table);
        STATE.row_from_n.set(count);
        let held = |i: u32| rx_id_klass(i) == KEY_CREATED && rx_id_pad(i) == PAD_ROW_HELD;
        let n = (0..count).filter(|&i| held(i)).count() as u32;
        let rows = if n != 0 { CBlock::<u64>::allocate(n as usize) } else { None };
        if let Some(block) = rows {
            for i in (0..count).filter(|&i| held(i)) {
                block.set_at(STATE.row_count.get() as usize, rx_id_portable(i));
                STATE.row_count.bump();
            }
        }
        STATE.rows.set(rows);
    }
    (STATE.rows.get(), STATE.row_count.get(), true)
}

/// C's join_gone_keys: the session's gone rows (the package's GONE, sorted) and their count; 0 without a loaded
/// package of version 13 or with none.
pub fn gone_keys() -> Option<(Address, u32)> {
    if rx_loaded() == 0 || rx_version() < VERSION_ROWS || rx_gone_count() == 0 {
        return None;
    }
    Some((rx_gone_first(), rx_gone_count()))
}

/// C's join_fixture_any: whether the GATE record holds the session's view of any fixture actor.
pub fn fixture_any(g: Gate) -> bool {
    (0..g.fixture_actors()).any(|a| g.fixture_view(a) != 0)
}
