//! The nav-only hash: every indexed row's navigation parts read again with the capture's checks and encoding,
//! hashed per row (C: world_nav_hash_core).
use x4::data::{component, navigation_controller, positional};
use x4::{Address, image};

use super::super::world_nav::{MOTION_BYTES, RAW_BYTES, Resolver, Snapshot, TIMING_BYTES};
use super::banks_read;
use super::c_api::{FindFn, canonical_vtable, find_call, nav_capture_with, nav_encode, reader};
use super::items_read::item_at;
use super::state::{STATE, nav_stage};
use super::types::BankPhase;

/// Bytes before the timing preimage of a row: the saved key, the marker and the encoding's flags.
const ROW_HEAD: usize = 8 + 1 + 4;
/// Bytes of a row without navigation parts: the saved key and the marker.
const ROW_SHORT: usize = 8 + 1;
/// Bytes of a row with navigation parts.
const ROW_BYTES: usize = ROW_HEAD + TIMING_BYTES + MOTION_BYTES;
/// A row's marker: the object is present, another controller moves it.
const MARKER_OTHER: u8 = 1;
/// A row's marker: the object has a navigation controller.
const MARKER_NAVIGATION: u8 = 2;

/// The hash object of the nav-only hash, made on first use.
fn hash_object() -> Option<x4::crypto::Sha256Hash> {
    if let Some(hash) = STATE.sha.nav.get() {
        return Some(hash);
    }
    let hash = STATE.sha.algorithm.get()?.create_hash()?;
    STATE.sha.nav.set(Some(hash));
    Some(hash)
}

/// The navigation parts of present row `item` (object `object`) into `row`; None when a check fails. Else the
/// row's length.
fn parts_encode(
    row: &mut [u8; ROW_BYTES],
    object: Address,
    runtime: u64,
    resolve: Resolver,
    banks: BankPhase,
) -> Option<usize> {
    let reader = reader();
    nav_stage(c"nav_object");
    let id = reader.read::<u64>(object.offset(component::RUNTIME_ID.offset))?;
    if id != runtime {
        return None;
    }
    let controller = Address::new(reader.read::<usize>(object.offset(positional::MOVEMENT_CONTROLLER))?);
    row[8] = MARKER_OTHER;
    let navigation = !controller.is_null()
        && reader.read::<usize>(controller).is_some_and(|vtable| {
            canonical_vtable(vtable) == image::address(navigation_controller::global::VTABLE.rva).value()
        });
    if !navigation {
        return Some(0);
    }
    let mut captured = Snapshot::ZERO;
    if !nav_capture_with(resolve, object, controller, runtime, &mut captured) {
        return None;
    }
    nav_stage(c"nav_phase_changed");
    if captured.links.read != banks.read || captured.links.write != banks.write {
        return None;
    }
    let mut timing = [0u8; TIMING_BYTES];
    let mut motion = [0u8; MOTION_BYTES];
    let mut raw = [0u8; RAW_BYTES];
    let mut flags = 0u32;
    nav_encode(&captured, &mut timing, &mut motion, &mut raw, &mut flags);
    row[8] = MARKER_NAVIGATION;
    row[9..ROW_HEAD].copy_from_slice(&flags.to_le_bytes());
    row[ROW_HEAD..ROW_HEAD + TIMING_BYTES].copy_from_slice(&timing);
    row[ROW_HEAD + TIMING_BYTES..].copy_from_slice(&motion);
    Some(ROW_BYTES)
}

/// The hash over the indexed rows through `find` (the object lookup) and `resolve` (references to portable
/// keys); None with the nav stage set where a check failed.
pub fn compute(find: FindFn, map: Address, resolve: Resolver) -> Option<[u8; 32]> {
    nav_stage(c"sha");
    let hash = hash_object()?;
    nav_stage(c"bank_phase");
    let mut banks = BankPhase::ZERO;
    if !banks_read::read(&mut banks) {
        return None;
    }
    let nav = &STATE.nav;
    let index = nav.index.get();
    let (mut gone, mut moved) = (0u64, 0u64);
    for k in 0..nav.index_count.get() {
        let item = item_at(index.expect("world_nav_index").at(k as usize));
        let mut row = [0u8; ROW_BYTES];
        row[..8].copy_from_slice(&item.saved.to_le_bytes());
        let mut length = ROW_SHORT;
        let object = find_call(find, map, item.runtime, 4);
        if object.is_null() {
            gone += 1;
        } else {
            match parts_encode(&mut row, object, item.runtime, resolve, banks)? {
                0 => moved += 1,
                bytes => length = bytes,
            }
        }
        if !hash.update(&row[..length]) {
            nav_stage(c"sha");
            return None;
        }
    }
    let mut out = [0u8; 32];
    if !hash.finish(&mut out) {
        nav_stage(c"sha");
        return None;
    }
    nav.gone.set(gone);
    nav.moved.set(moved);
    nav_stage(c"complete");
    Some(out)
}
