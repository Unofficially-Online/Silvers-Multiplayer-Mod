//! Region 'sim': the region pass's view point, Sector and Cluster from the simulation (C's rc_rsim_ancestor behind
//! stubs 57 and 58 of 0xeea8a0, with rc_addref, rc_view_bank and rc_cached_ancestor). With 'sim' on and a stand-in
//! set, the ancestor comes from the +0x70 parents (the extra store's view point first), X4's cached answer is read
//! too and differences counted; else X4's call. The answer carries X4's reference as X4's own call does. Region
//! pass thread (the object and cluster ID it leaves are read by the position stub and the field stores).
use x4::c::Opaque;
use x4::data::{class_id, component, thread_state};
use x4::{Address, Ordering, image, tls};

use super::ancestors_find::ancestor;
use super::c_api::{call_native_ancestor, stub_count};
use super::poses_latch::parent_of;
use super::slots_locate::manager_camera;
use super::standin_answers_get::is_class;
use super::state::STATE;
use super::types::{RSIM_CLUSTER_CALL, RSIM_SECTOR_CALL};
use super::world_watch::standin;

/// Parents walked through the view cache.
const CACHED_DEPTH: u32 = 32;

/// X4's reference on a component it hands out: state 1 -> 2, count up (C's rc_addref; X4's own handing out).
pub fn add_reference(component_at: Address) {
    component_at.offset(component::REFERENCE_STATE).compare_exchange_i32(1, 2);
    component_at.offset(component::REFERENCE_COUNT).increment_i32();
}

/// The bank of the calling thread's view cache reads: the latest one on a thread with a view, else the published.
pub fn view_bank() -> u32 {
    let view = tls::block_load::<i32>(thread_state::VIEW_SELECTOR).unwrap_or(0);
    let index = if view != 0 {
        component::global::VIEW_CACHE_LATEST_INDEX
    } else {
        component::global::VIEW_CACHE_INDEX
    };
    image::address(index.rva).read::<u32>().unwrap_or(0) & 1
}

/// `object`'s cached parent in view bank `bank` (guarded); None when unreadable.
fn cached_parent(object: Address, bank: u32) -> Option<Address> {
    let at = component::VIEW_CACHE + bank as usize * component::VIEW_CACHE_STRIDE;
    object.offset(at).read::<usize>().map(Address::new)
}

/// The first cached ancestor of class `class` (the object itself first when `itself`; C's rc_cached_ancestor).
pub fn cached_ancestor(object: Address, class: u32, itself: bool) -> Address {
    let bank = view_bank();
    let mut at = object;
    if !itself && !at.is_null() {
        match cached_parent(at, bank) {
            Some(parent) => at = parent,
            None => return Address::NULL,
        }
    }
    let mut depth = 0;
    while !at.is_null() && depth < CACHED_DEPTH {
        if is_class(at, class) {
            return at;
        }
        match cached_parent(at, bank) {
            Some(parent) => at = parent,
            None => return Address::NULL,
        }
        depth += 1;
    }
    Address::NULL
}

/// Which ancestor a stub answers.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Which {
    /// The view point's Sector (stub 57).
    Sector,
    /// The Sector's Cluster (stub 58).
    Cluster,
}

/// The Sector or Cluster of `object` (its parent's when `itself` is 0) into `out` (C's rc_rsim_ancestor; X4's byte).
pub fn rsim_ancestor(which: Which, object: Address, out: Address, itself: u8) -> Address {
    let (call, class) = match which {
        Which::Sector => (RSIM_SECTOR_CALL, component::CLASS_SECTOR),
        Which::Cluster => (RSIM_CLUSTER_CALL, class_id::proposed::CLUSTER),
    };
    stub_count(call);
    let extra = if which == Which::Cluster { Address::NULL } else { STATE.rsim_view.get() };
    if STATE.rsim.get() == 0 || object.is_null() || standin(manager_camera()).is_null() {
        if which == Which::Sector {
            STATE.rsim_object.set(object);
        }
        return call_native_ancestor(which, Opaque::of_value(object.value()), out, itself);
    }
    let from = if extra.is_null() { object } else { extra };
    let mut start = from;
    if itself == 0 && !start.is_null() {
        start = parent_of(start).unwrap_or(Address::NULL);
    }
    let found = if start.is_null() { Address::NULL } else { ancestor(start, class) };
    if extra.is_null() && cached_ancestor(object, class, itself != 0) != found {
        STATE.rsim_parents.fetch_add(1, Ordering::SeqCst);
    }
    if !found.is_null() {
        add_reference(found);
    }
    match which {
        Which::Sector => STATE.rsim_object.set(from),
        Which::Cluster => {
            let id = if found.is_null() {
                0
            } else {
                found.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0)
            };
            STATE.fs_cluster_id.set(id);
        }
    }
    out.store_plain(found.value());
    out
}
