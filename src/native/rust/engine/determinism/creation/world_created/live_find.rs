//! The live table: a dense array plus two linear-probe indexes (by runtime ID, by created ID), at most half full;
//! the portable lookups and the per-frame maps (C's world_created/ids.h, "The live table").
use x4::Ordering;

use super::ids_compute::home;
use super::state::{Index, Map, STATE};
use super::types::{BATCH_MAP, CREATED_BIT, INDEX, Live, MAP_SCRAMBLE, MapSlot};

/// Which key an index holds.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum By {
    /// The runtime ID (C's by_id 0).
    Runtime,
    /// The created ID (C's by_id 1).
    Id,
}

impl By {
    /// C's `by_id` argument.
    pub fn from_c(by_id: i32) -> By {
        if by_id != 0 { By::Id } else { By::Runtime }
    }

    /// The index this key lives in.
    pub fn index(self) -> Index {
        match self {
            By::Runtime => STATE.by_runtime.get(),
            By::Id => STATE.by_id.get(),
        }
        .expect("created index")
    }
}

/// The live table (C dereferences it).
fn live() -> x4::OwnTable<Live, { super::types::LIVE }> {
    STATE.live.get().expect("created_live")
}

/// The key of the live entry at `position` (C's created_index_key).
pub fn index_key(position: u32, by: By) -> u64 {
    let entry = live().at(position as usize);
    match by {
        By::Runtime => entry.runtime,
        By::Id => entry.created,
    }
}

/// The slot of `key` in `index`: where it is, or the empty slot that ends its probe (C's created_index_slot).
pub fn index_slot(index: Index, by: By, key: u64) -> u32 {
    let mut slot = home(key, INDEX);
    while index.at(slot) != 0 && index_key(index.at(slot) - 1, by) != key {
        slot = (slot + 1) & (INDEX - 1);
    }
    slot as u32
}

/// Empty `hole` and shift the probe chain after it back (C's created_index_erase).
pub fn index_erase(index: Index, by: By, hole: u32) {
    let mut hole = hole as usize;
    let mut next = (hole + 1) & (INDEX - 1);
    while index.at(next) != 0 {
        let entry_home = home(index_key(index.at(next) - 1, by), INDEX);
        // Shift back unless the entry's home lies cyclically in (hole, next].
        if (next.wrapping_sub(entry_home) & (INDEX - 1)) >= (next.wrapping_sub(hole) & (INDEX - 1)) {
            index.set_at(hole, index.at(next));
            hole = next;
        }
        next = (next + 1) & (INDEX - 1);
    }
    index.set_at(hole, 0);
}

/// The created ID of a live runtime ID, 0 when none or before the tables exist (C's created_find_runtime).
pub fn find_runtime(runtime: u64) -> u64 {
    let Some(index) = STATE.by_runtime.get() else {
        return 0;
    };
    if runtime == 0 {
        return 0;
    }
    let slot = index_slot(index, By::Runtime, runtime) as usize;
    if index.at(slot) != 0 { live().at(index.at(slot) as usize - 1).created } else { 0 }
}

/// The runtime ID of a live created ID, 0 when none (C's created_find_id).
pub fn find_id(id: u64) -> u64 {
    let Some(index) = STATE.by_id.get() else {
        return 0;
    };
    if id == 0 {
        return 0;
    }
    let slot = index_slot(index, By::Id, id) as usize;
    if index.at(slot) != 0 { live().at(index.at(slot) as usize - 1).runtime } else { 0 }
}

/// Add a live identity; false when the table is full or either key is present (C's created_live_add).
pub fn live_add(runtime: u64, id: u64, tick: u32) -> bool {
    let count = STATE.live_count.get();
    if count as usize >= super::types::LIVE {
        return false;
    }
    let by_runtime = By::Runtime.index();
    let by_id = By::Id.index();
    let a = index_slot(by_runtime, By::Runtime, runtime) as usize;
    let b = index_slot(by_id, By::Id, id) as usize;
    if by_runtime.at(a) != 0 || by_id.at(b) != 0 {
        return false;
    }
    live().set_at(count as usize, Live { runtime, created: id, tick, captured: 0 });
    let count = count + 1;
    STATE.live_count.set(count);
    by_runtime.set_at(a, count);
    by_id.set_at(b, count);
    if count > STATE.peak.get() {
        STATE.peak.set(count);
    }
    true
}

/// Remove the live entry at `position`; the last entry moves into its place (C's created_live_remove).
pub fn live_remove(position: u32) {
    let by_runtime = By::Runtime.index();
    let by_id = By::Id.index();
    let entry = live().at(position as usize);
    index_erase(by_runtime, By::Runtime, index_slot(by_runtime, By::Runtime, entry.runtime));
    index_erase(by_id, By::Id, index_slot(by_id, By::Id, entry.created));
    let last = STATE.live_count.get() - 1;
    STATE.live_count.set(last);
    if position == last {
        return;
    }
    let moved = live().at(last as usize);
    live().set_at(position as usize, moved);
    by_runtime.set_at(index_slot(by_runtime, By::Runtime, moved.runtime) as usize, position + 1);
    by_id.set_at(index_slot(by_id, By::Id, moved.created) as usize, position + 1);
}

/// Whether the module is armed (C's created_enabled).
pub fn enabled() -> bool {
    STATE.armed.load(Ordering::SeqCst) != 0
}

/// The created ID of a runtime ID, for captures and Lua; 0 when off or unknown (C's created_lookup).
pub fn lookup(runtime: u64) -> u64 {
    if !enabled() || runtime == 0 {
        return 0;
    }
    STATE.lock.with_shared(|| find_runtime(runtime))
}

/// The runtime ID of a created ID; 0 when off, not a created ID or unknown (C's created_runtime_of).
pub fn runtime_of(id: u64) -> u64 {
    if !enabled() || id & CREATED_BIT == 0 {
        return 0;
    }
    STATE.lock.with_shared(|| find_id(id))
}

/// The portable key of a runtime ID: the saved one, else the created one (C's world_identity_portable).
pub fn portable(runtime: u64) -> u64 {
    let saved = super::c_api::world_identity_lookup(runtime);
    if saved != 0 { saved } else { lookup(runtime) }
}

/// The slot of `key` in a per-frame map: its slot this stamp, or the first slot of another stamp (C's
/// created_map_slot).
pub fn map_slot(map: Map, key: u64) -> usize {
    let stamp = STATE.stamp.get();
    let mut slot = home(key ^ MAP_SCRAMBLE, BATCH_MAP);
    loop {
        let entry: MapSlot = map.at(slot);
        if entry.stamp != stamp || entry.key == key {
            return slot;
        }
        slot = (slot + 1) & (BATCH_MAP - 1);
    }
}
