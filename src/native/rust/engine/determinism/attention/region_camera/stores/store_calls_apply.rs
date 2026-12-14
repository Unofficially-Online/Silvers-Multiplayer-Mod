//! X4's store calls carried out on every store (C's rc_fs_exclude, rc_fs_removed): an exclusion the generation
//! makes (stub 65 at 0xee9029: X4's 0xeed4c0(store, a, b, c, size, &position, d)) reaches every store that keeps
//! the generating pass's holder (X4's own only when it keeps it); the fields RegionManager::Run removes (stub 63 at
//! 0xef324a: X4's 0xef2e90(manager)) first leave every extra store's entries under the manager's lock.
use x4::c::Opaque;
use x4::data::{region_entry, region_manager};
use x4::sync::X4Lock;
use x4::{Address, image};

use super::super::c_api::{call_target, stub_count};
use super::super::state::{FsExcludeFn, FsFieldOutFn, FsStoreFn, STATE};
use super::super::types::{FS_EXCLUDE_CALL, FS_REMOVED_CALL, STANDINS};
use super::field_stores_find::{entries, holder, levels, store_of};

/// An address as C's `void *`.
fn opaque(at: Address) -> Opaque {
    Opaque::of_value(at.value())
}

/// The exclusion's arguments after the store (X4's pointers, the size, &position).
pub struct Exclusion {
    /// X4's first pointer.
    pub a: Opaque,
    /// X4's second pointer.
    pub b: Opaque,
    /// X4's third pointer.
    pub c: Opaque,
    /// The level's size.
    pub size: i32,
    /// &position (three floats).
    pub position: *mut f32,
    /// X4's last pointer.
    pub d: Opaque,
}

/// The exclusion stub (C's rc_fs_exclude): counted; X4's call alone without field stores or a pass's holder.
pub fn exclude(store: Opaque, x: &Exclusion) {
    stub_count(FS_EXCLUDE_CALL);
    let native: FsExcludeFn = STATE
        .fs_exclude_test
        .get()
        .unwrap_or_else(|| call_target(FS_EXCLUDE_CALL).as_c_fn().expect("rc_calls[RC_FS_EXCLUDE_CALL]"));
    let call = |to: Opaque| native(to, x.a, x.b, x.c, x.size, x.position, x.d);
    if STATE.field_stores.get() == 0 || STATE.fs_cluster_id.get() == 0 {
        call(store);
        return;
    }
    for s in 0..STANDINS {
        let other = store_of(s as u32);
        let kept = s == 0 || !STATE.fs_owner.at(s).is_null();
        if !other.is_null() && kept && holder(other) == STATE.fs_cluster_id.get() {
            call(opaque(other));
        }
    }
}

/// The removed fields' stub (C's rc_fs_removed): counted; each removed field out of every extra store's entries
/// (X4's 0xee66a0 per entry, in field, store, level and entry order) under the manager's lock; then X4's pass.
pub fn removed(manager: Address) {
    stub_count(FS_REMOVED_CALL);
    let native: FsStoreFn = STATE
        .fs_removed_test
        .get()
        .unwrap_or_else(|| call_target(FS_REMOVED_CALL).as_c_fn().expect("rc_calls[RC_FS_REMOVED_CALL]"));
    if STATE.field_stores.get() != 0 && !manager.is_null() {
        let out: FsFieldOutFn = STATE.fs_field_out_test.get().unwrap_or_else(|| {
            image::address(region_entry::proposed::function::REMOVE_FIELD.rva)
                .as_c_fn()
                .expect("region_entry.remove_field")
        });
        X4Lock::at(manager.offset(region_manager::LOCK)).plain(|| {
            let begin = manager.offset(region_manager::REMOVED_FIELDS_BEGIN).load_plain::<Address>();
            let end = manager.offset(region_manager::REMOVED_FIELDS_END).load_plain::<Address>();
            let mut f = begin;
            while !f.is_null() && f < end {
                let field = Opaque::of_value(f.load_plain::<usize>());
                for s in 1..STANDINS {
                    let store = STATE.fs_store.at(s);
                    if store.is_null() {
                        continue;
                    }
                    for level in levels(store) {
                        for x in entries(level) {
                            out(opaque(x), field);
                        }
                    }
                }
                f = f.offset(8);
            }
        });
    }
    native(opaque(manager));
}
