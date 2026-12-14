//! The stub of a field's record return (C's rc_fs_return, rc_fs_holds; stub 66 at 0xedca2f: X4's 0xeed700(store,
//! field, object, cluster)). A record goes back where it came from: first the store whose cell with content holds
//! the object (X4's store would take it into an entry it holds without content, the record lost), then X4's
//! order: the store X4 named when it keeps the cluster, then every extra store keeping it. Store levels and their
//! keys are int32; the cell test is 0xeed700's in f32 exactly as C (SIM-FLOAT: it picks the store).
use x4::c::Opaque;
use x4::data::{component, region_entry, region_store_level};
use x4::{Address, Ordering};

use super::super::c_api::{call_target, stub_count};
use super::super::fill::field_objects_apply;
use super::super::state::{FsReturnFn, STATE};
use super::super::transform_get::{thread_time, transform_in};
use super::super::types::{FS_RETURN_CALL, STANDINS};
use super::field_stores_find::{entries, holder, levels, store_of};

/// An address as C's `void *`.
fn opaque(at: Address) -> Opaque {
    Opaque::of_value(at.value())
}

/// The cluster's runtime ID (guarded read; 0 when unreadable, C's id as read_local left it).
fn cluster_id(cluster: Address) -> u64 {
    let mut bytes = [0u8; 8];
    let _ = cluster.offset(component::RUNTIME_ID.offset).read_into(&mut bytes);
    u64::from_le_bytes(bytes)
}

/// A store's entry of level `chunk` whose cell holds `pos` (the holder's axes; Chebyshev distance under half a
/// cell, y then z) has content (C's rc_fs_holds); the first such entry answers.
pub fn holds(store: Address, chunk: i32, pos: [f32; 3]) -> bool {
    for level in levels(store) {
        let key = level.offset(region_store_level::proposed::SIZE).load_plain::<i32>();
        if key != chunk {
            continue;
        }
        let step = key as f32 * 2000.0f32;
        let half = key as f32 * 1000.0f32;
        for e in entries(level) {
            let xyz =
                [e.load_plain::<i32>(), e.offset(4).load_plain::<i32>(), e.offset(8).load_plain::<i32>()];
            let mut d = (pos[0] - xyz[0] as f32 * step).abs();
            let dy = (pos[1] - xyz[1] as f32 * step).abs();
            let dz = (pos[2] - xyz[2] as f32 * step).abs();
            if dy > d {
                d = dy;
            }
            if dz > d {
                d = dz;
            }
            if d < half {
                return !e.offset(region_entry::proposed::ZONE).load_plain::<Address>().is_null();
            }
        }
    }
    false
}

/// The store whose cell with content holds the object, given the record when found (Some: its answer, counted
/// when not X4's; None: no such store, or it refused and X4's order follows).
fn holding_store(
    native: FsReturnFn,
    field: Address,
    object: Address,
    cluster: Address,
    id: u64,
) -> Option<i8> {
    let pos = transform_in(object, thread_time(), cluster).m;
    let chunk = field_objects_apply::level(field);
    let mut s = 0;
    while chunk > 0 && s < STANDINS {
        let store = store_of(s as u32);
        let kept = !store.is_null() && (s == 0 || !STATE.fs_owner.at(s).is_null()) && holder(store) == id;
        if kept && holds(store, chunk, [pos[0], pos[1], pos[2]]) {
            let r = native(opaque(store), opaque(field), opaque(object), opaque(cluster));
            if r == 0 {
                return None;
            }
            if s != 0 {
                STATE.fs_returns.fetch_add(1, Ordering::SeqCst);
            }
            return Some(r);
        }
        s += 1;
    }
    None
}

/// The stub (C's rc_fs_return): counted; X4's call alone without field stores or a cluster.
pub fn record_return(store: Address, field: Address, object: Address, cluster: Address) -> i8 {
    stub_count(FS_RETURN_CALL);
    let native: FsReturnFn = STATE
        .fs_return_test
        .get()
        .unwrap_or_else(|| call_target(FS_RETURN_CALL).as_c_fn().expect("rc_calls[RC_FS_RETURN_CALL]"));
    let call = |to: Address| native(opaque(to), opaque(field), opaque(object), opaque(cluster));
    if STATE.field_stores.get() == 0 || cluster.is_null() {
        return call(store);
    }
    let id = cluster_id(cluster);
    if !field.is_null()
        && !object.is_null()
        && id != 0
        && let Some(r) = holding_store(native, field, object, cluster, id)
    {
        return r;
    }
    if id == 0 || holder(store) == id {
        let r = call(store);
        if r != 0 {
            return r;
        }
    }
    for s in 1..STANDINS {
        let other = STATE.fs_store.at(s);
        if !other.is_null() && !STATE.fs_owner.at(s).is_null() && holder(other) == id && call(other) != 0 {
            STATE.fs_returns.fetch_add(1, Ordering::SeqCst);
            return 1;
        }
    }
    0
}
