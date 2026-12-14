//! The stand-in cameras on the view page: their records, their anchors before an evaluation, and the latch that
//! starts and stops them (C's vcam_record, vcam_anchors, vcam_latch).
use core::ffi::c_void;

use x4::c::c_int;
use x4::data::{camera, cutscene, overlay_camera, universe};
use x4::{Address, image, mem};

use super::c_api;
use super::shots_note::{anchor_resolve, cutscene_listed};
use super::state::STATE;
use super::types::{MAX, PAGE, RECORD_STRIDE, SIZE, Shot};

/// Offset on the view page of stand-in `i`'s camera record.
fn record_offset(i: usize) -> usize {
    PAGE + i * RECORD_STRIDE
}

/// Offset on the view page of slot `i` of the shadow universe's camera list.
fn camera_slot_offset(i: usize) -> usize {
    c_api::PAGE_SHADOW + universe::CAMERAS + i * 8
}

/// Stand-in i's camera record on the view page (C's vcam_record).
pub fn record(i: usize) -> *mut u8 {
    c_api::view_page().wrapping_add(record_offset(i))
}

/// Before an evaluation that sees the stand-ins: each anchor found again by its ID; gone ones show nothing.
pub fn anchors_place() {
    let page = c_api::view_page();
    for i in 0..STATE.shown.get() as usize {
        let anchor = anchor_resolve(STATE.shown_ids.at(i)) as u64;
        mem::own_store_u64(page, record_offset(i) + camera::ANCHOR, anchor);
        mem::own_store_u64(page, record_offset(i) + c_api::RECORD_ANCHOR_SECOND, anchor);
        mem::own_copy(page.wrapping_add(record_offset(i) + camera::ACTIVE), &[u8::from(anchor != 0)]);
    }
}

/// The latch (the frame thread, under the lock, every client's same tick): ended and orphaned shots stop,
/// noted ones start; the shadow's camera list is written and every changed anchor's chain recomputed.
pub fn cameras_latch() {
    let page = c_api::view_page();
    if STATE.armed.get() == 0 || page.is_null() {
        return;
    }
    let mut changed = [core::ptr::null_mut::<c_void>(); MAX * 2];
    let mut n = 0usize;
    let mut shown = 0usize;
    for i in 0..MAX {
        let mut e = STATE.shots.at(i);
        if e.used == 0 {
            continue;
        }
        let anchor = anchor_first(&mut e);
        if !shot_alive(&e) || anchor.is_null() {
            if e.ended == 0 {
                STATE.dropped.bump();
            }
            if anchor.is_null() {
                STATE.gone.bump();
            }
            if e.shown != 0 && !anchor.is_null() && n < MAX * 2 {
                changed[n] = anchor;
                n += 1;
            }
            STATE.shots.set_at(i, Shot::FREE);
            continue;
        }
        if e.shown == 0 {
            e.shown = 1;
            if n < MAX * 2 {
                changed[n] = anchor;
                n += 1;
            }
        }
        STATE.shots.set_at(i, e);
        stand_in_write(page, shown, e.id);
        shown += 1;
    }
    for i in shown..MAX {
        mem::own_zero(page, camera_slot_offset(i), 8);
    }
    mem::own_store_u64(page, c_api::PAGE_SHADOW + universe::proposed::CAMERA_COUNT.offset, shown as u64);
    STATE.shown.set(shown as u32);
    if shown as u64 > STATE.peak.get() {
        STATE.peak.set(shown as u64);
    }
    anchors_place();
    for &anchor in &changed[..n] {
        c_api::chain_refresh(anchor);
        STATE.chains.bump();
    }
}

/// The entry's anchor now; at its first latch the camera's anchor, else the shot's target (counted).
fn anchor_first(e: &mut Shot) -> *mut c_void {
    let mut anchor = anchor_resolve(e.id);
    if e.shown == 0 && e.target != 0 {
        if !anchor.is_null() {
            STATE.at_camera.bump();
        } else {
            anchor = anchor_resolve(e.target);
            if !anchor.is_null() {
                e.id = e.target;
                STATE.at_target.bump();
            }
        }
        e.target = 0;
    } else if e.shown == 0 {
        STATE.at_target.bump();
    }
    anchor
}

/// Not ended, its cutscene still listed as a simulation cutscene and still the same cutscene.
fn shot_alive(e: &Shot) -> bool {
    e.ended == 0
        && cutscene_listed(e.cutscene) == 1
        && e.cutscene.offset(cutscene::ID).read::<c_int>() == Some(e.cutscene_id)
}

/// Stand-in `slot`: a cleared camera record with the cutscene camera's vtable, its anchor ID kept, and its slot in
/// the shadow universe's camera list.
fn stand_in_write(page: *mut u8, slot: usize, id: u64) {
    let vtable = image::p(overlay_camera::global::VTABLE.rva) as u64;
    mem::own_zero(page, record_offset(slot), SIZE);
    mem::own_store_u64(page, record_offset(slot), vtable);
    STATE.shown_ids.set_at(slot, id);
    mem::own_store_u64(page, camera_slot_offset(slot), page.wrapping_add(record_offset(slot)) as u64);
}

/// The record of a stand-in, by its address (the tests' vcam_record).
pub fn record_of(i: u32) -> Address {
    Address::new(record(i as usize) as usize)
}
