//! X4's active list after X4's store pass (C's rc_fs_relist, rc_fs_seen). X4's store unload (0xeeb530) empties
//! the active list, which the fill, the render pass and the AI's search walk; the other stores' entries kept their
//! zones but were never listed again. So every extra store's entry with a zone that the list does not hold goes to
//! its end, in store, level and entry order, under the list's lock: a plain store where there is room, X4's vector
//! insert where it is full (counted: relisted). An entry's own reset takes it out of the list itself. A list
//! longer than half the pointer set is left alone (counted: failed). Region thread; plain loads and stores.
use x4::c::Opaque;
use x4::data::{region_entry, region_store};
use x4::sync::X4Lock;
use x4::{Address, Ordering, image};

use super::super::state::{FsInsertFn, STATE};
use super::super::types::{FS_LISTED, STANDINS};
use super::field_stores_find::{entries, global_store, levels};

/// The slot a pointer's search starts at (a multiplicative hash of the pointer's bits above 4).
fn start(p: usize) -> usize {
    ((((p as u64) >> 4).wrapping_mul(0x9e37_79b9_7f4a_7c15) >> 40) as usize) & (FS_LISTED - 1)
}

/// `p` is in the set (C's rc_fs_seen); with `add`, entered at the first free slot when absent. A full set
/// answers 0 and takes nothing.
fn seen(set: &mut [usize], p: usize, add: bool) -> bool {
    let mut i = start(p);
    for _ in 0..FS_LISTED {
        if set[i] == p {
            return true;
        }
        if set[i] == 0 {
            if add {
                set[i] = p;
            }
            return false;
        }
        i = (i + 1) & (FS_LISTED - 1);
    }
    false
}

/// The relist under the list's lock (`g` X4's store, `set` the cleared pointer set).
fn relist_locked(g: Address, set: &mut [usize], insert: FsInsertFn) {
    let begin = g.offset(region_store::proposed::ACTIVE_BEGIN).load_plain::<usize>();
    let end = g.offset(region_store::proposed::ACTIVE_END).load_plain::<usize>();
    let mut count = if begin != 0 && end > begin { (end - begin) / 8 } else { 0 };
    if count * 2 > FS_LISTED {
        STATE.fs_failed.fetch_add(1, Ordering::SeqCst);
        return;
    }
    set.fill(0);
    for i in 0..count {
        seen(set, Address::new(begin + i * 8).load_plain::<usize>(), true);
    }
    for s in 1..STANDINS {
        let store = STATE.fs_store.at(s);
        if store.is_null() || STATE.fs_owner.at(s).is_null() {
            continue;
        }
        for level in levels(store) {
            for x in entries(level) {
                if x.offset(region_entry::proposed::ZONE).load_plain::<Address>().is_null()
                    || seen(set, x.value(), false)
                {
                    continue;
                }
                if (count + 1) * 2 > FS_LISTED {
                    STATE.fs_failed.fetch_add(1, Ordering::SeqCst);
                    return;
                }
                let at = g.offset(region_store::proposed::ACTIVE_END).load_plain::<Address>();
                let cap = g.offset(region_store::proposed::ACTIVE_CAPACITY).load_plain::<Address>();
                if !at.is_null() && at != cap {
                    at.store_plain(x.value());
                    g.offset(region_store::proposed::ACTIVE_END).store_plain(at.offset(8));
                } else {
                    let mut value = x.value();
                    let vector = Opaque::of_value(g.offset(region_store::proposed::ACTIVE_BEGIN).value());
                    insert(vector, Opaque::of_value(at.value()), Opaque::of_value(&raw mut value as usize));
                }
                seen(set, x.value(), true);
                count += 1;
                STATE.fs_relisted.fetch_add(1, Ordering::SeqCst);
            }
        }
    }
}

/// The extra stores' entries with a zone back into X4's active list (C's rc_fs_relist); nothing without X4's
/// store.
pub fn relist() {
    let g = global_store();
    if g.is_null() {
        return;
    }
    let insert: FsInsertFn = STATE.fs_insert_test.get().unwrap_or_else(|| {
        image::address(x4::data::std::proposed::function::VECTOR_INSERT.rva)
            .as_c_fn()
            .expect("std.vector_insert")
    });
    X4Lock::at(g.offset(region_store::proposed::LOCK))
        .plain(|| STATE.fs_listed.with_mut(|set| relist_locked(g, set, insert)));
}
