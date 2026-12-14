//! Which store (C's rc_fs_global_store, rc_fs_store_of, rc_fs_holder): store 0 is X4's own (the region
//! manager's, at +0x60), store i the extra store of view point i (NULL until the first pass that needs it); a
//! store's holder is the id of the cluster whose cells it keeps (0: none). A store's levels and a level's
//! entries in X4's order (C's RC_FS_LEVELS and its entry loops). Plain loads, as C.
use x4::data::{region_entry, region_manager, region_store, region_store_level};
use x4::{Address, image};

use super::super::fill::tree_nodes_find::next;
use super::super::state::STATE;
use super::super::types::STANDINS;

/// X4's store (C's rc_fs_global_store): the region manager's, NULL while there is no manager (a volatile
/// read).
pub fn global_store() -> Address {
    let manager = image::address(region_manager::global::INSTANCE.rva).load_plain::<Address>();
    if manager.is_null() { Address::NULL } else { manager.offset(region_manager::STORE) }
}

/// The store of index `s` (C's rc_fs_store_of): 0 X4's, 1..STANDINS-1 a view point's, NULL past them.
pub fn store_of(s: u32) -> Address {
    match s as usize {
        0 => global_store(),
        i if i < STANDINS => STATE.fs_store.at(i),
        _ => Address::NULL,
    }
}

/// A store's holder cluster id (C's rc_fs_holder): 0 for a NULL store.
pub fn holder(store: Address) -> u64 {
    if store.is_null() { 0 } else { store.offset(region_store::proposed::HOLDER).load_plain::<u64>() }
}

/// Start with the leftmost level, or advance from the level whose body has just run.
/// The tree header is the end sentinel. C quiet_cells sees the same null result for either end.
pub fn level_after(store: Address, previous: Address) -> Address {
    let level = if previous.is_null() {
        store.offset(region_store::proposed::LEVELS_LEFTMOST).load_plain::<Address>()
    } else {
        next(previous)
    };
    if level == store { Address::NULL } else { level }
}

/// Advance only when the caller requests the next level, including after a continue.
pub fn levels(store: Address) -> impl Iterator<Item = Address> {
    let mut previous = Address::NULL;
    core::iter::from_fn(move || {
        previous = level_after(store, previous);
        (!previous.is_null()).then_some(previous)
    })
    .fuse()
}

/// A level's entries (C's `for (x = begin; x && x < end; x += RC_FS_ENTRY)`, both bounds read first).
pub fn entries(level: Address) -> impl Iterator<Item = Address> {
    let begin = level.offset(region_store_level::proposed::ENTRIES).load_plain::<Address>();
    let end = level.offset(region_store_level::proposed::ENTRIES_END).load_plain::<Address>();
    core::iter::successors(Some(begin), |e| Some(e.offset(region_entry::proposed::SIZE as usize)))
        .take_while(move |e| !e.is_null() && *e < end)
}
