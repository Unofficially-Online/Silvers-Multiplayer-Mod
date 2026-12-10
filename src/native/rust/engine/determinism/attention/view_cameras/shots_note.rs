//! A refused attention call at a shot's site noted for the next latch, and the reads of a shot (C's vcam_listed,
//! vcam_resolve, vcam_note).
use core::ffi::c_void;

use x4::c::c_int;
use x4::data::{camera, component, cutscene, cutscene_manager, cutscene_shot, shot_camera, universe_id};
use x4::{Address, image, mem};

use super::c_api;
use super::state::STATE;
use super::types::{LIST_MAX, MAX, Shot};

/// 1: the cutscene is in the manager's list of simulation cutscenes; 2: in its other list; 0: neither.
pub fn cutscene_listed(cutscene: Address) -> c_int {
    if cutscene.is_null() {
        return 0;
    }
    let base = STATE.base.get().as_c();
    let manager = match mem::read::<usize>(image::b(base, cutscene_manager::global::INSTANCE.rva)) {
        Some(manager) if manager != 0 => Address::new(manager),
        _ => return 0,
    };
    for which in 0..2u32 {
        let list = if which != 0 {
            cutscene_manager::proposed::SECOND_CUTSCENE_LIST
        } else {
            cutscene_manager::CUTSCENES
        };
        let sentinel = match manager.offset(list).read::<usize>() {
            Some(sentinel) if sentinel != 0 => Address::new(sentinel),
            _ => continue,
        };
        let Some(first) = sentinel.read::<usize>() else {
            continue;
        };
        if list_holds(sentinel, Address::new(first), cutscene) {
            return which as c_int + 1;
        }
    }
    0
}

/// The walk of one list from `node` to its sentinel (at most LIST_MAX steps; an unreadable node ends it): true
/// when `cutscene` is in it.
fn list_holds(sentinel: Address, mut node: Address, cutscene: Address) -> bool {
    let mut steps = 0;
    while !node.is_null() && node != sentinel && steps < LIST_MAX {
        let Some(at) = node.offset(c_api::LIST_NODE_VALUE).read::<usize>() else {
            return false;
        };
        if at == cutscene.value() {
            return true;
        }
        let Some(next) = node.read::<usize>() else {
            return false;
        };
        node = Address::new(next);
        steps += 1;
    }
    false
}

/// The component with this runtime ID, through X4's registry; NULL when it is gone (C's vcam_resolve).
pub fn anchor_resolve(id: u64) -> *mut c_void {
    if id == 0 {
        return core::ptr::null_mut();
    }
    let Some(find) = STATE.find.get() else {
        return core::ptr::null_mut();
    };
    let base = STATE.base.get().as_c();
    match mem::read::<usize>(image::b(base, universe_id::global::MAP.rva)) {
        Some(map) if map != 0 => find(map as *mut c_void, id, 4),
        _ => core::ptr::null_mut(),
    }
}

/// A refused evaluation at one of the shots' sites (under the evaluation's lock): noted for the next latch.
pub fn shot_note(site: u32) {
    let animated = STATE.animated.get() != 0;
    if STATE.armed.get() == 0
        || (site != c_api::SITE_END
            && site != c_api::SITE_SHOT
            && !(animated && site == c_api::SITE_ANIMATED))
    {
        return;
    }
    if site == c_api::SITE_ANIMATED {
        STATE.animated_notes.bump();
    }
    let shot = Address::new(c_api::frame_register(site, c_int::from(site != c_api::SITE_END)) as usize);
    if shot.is_null() {
        STATE.no_shot.bump();
        return;
    }
    if site == c_api::SITE_END {
        shot_end(shot);
        return;
    }
    let Some((cutscene, cutscene_id, id)) = shot_read(shot) else {
        STATE.no_shot.bump();
        return;
    };
    let (id, at_id) = anchor_choose(shot, id);
    let listed = cutscene_listed(cutscene);
    if listed != 1 {
        if listed != 0 {
            STATE.local.bump();
        } else {
            STATE.other.bump();
        }
        return;
    }
    shot_add(Shot { shot, cutscene, id, target: at_id, cutscene_id, used: 1, ..Shot::FREE });
}

/// The shot's end: every live entry of the shot ends.
fn shot_end(shot: Address) {
    for i in 0..MAX {
        let mut e = STATE.shots.at(i);
        if e.used != 0 && e.shot == shot && e.ended == 0 {
            e.ended = 1;
            STATE.shots.set_at(i, e);
            STATE.ends.bump();
        }
    }
}

/// The shot's cutscene, the cutscene's ID and the shot's target ID, read in C's order; None when one fails.
fn shot_read(shot: Address) -> Option<(Address, c_int, u64)> {
    let owner = shot.offset(shot_camera::PLAYBACK).read::<usize>().filter(|&owner| owner != 0)?;
    let cutscene = Address::new(owner)
        .offset(cutscene_shot::proposed::CUTSCENE)
        .read::<usize>()
        .filter(|&cutscene| cutscene != 0)?;
    let cutscene = Address::new(cutscene);
    let cutscene_id = cutscene.offset(cutscene::ID).read::<c_int>()?;
    let id = shot.offset(shot_camera::TARGET_ID).read::<u64>().filter(|&id| id != 0)?;
    Some((cutscene, cutscene_id, id))
}

/// Anchor where X4's own camera is (an animated shot's is inside its target): (anchor ID, fallback target ID);
/// the fallback is 0 when the camera's anchor is the target itself or unreadable.
fn anchor_choose(shot: Address, id: u64) -> (u64, u64) {
    let camera_anchor = shot
        .offset(shot_camera::OVERLAY_CAMERA)
        .read::<usize>()
        .filter(|&camera| camera != 0)
        .and_then(|camera| Address::new(camera).offset(camera::ANCHOR).read::<usize>())
        .filter(|&at| at != 0)
        .and_then(|at| Address::new(at).offset(component::RUNTIME_ID.offset).read::<u64>())
        .filter(|&at_id| at_id != 0 && at_id != id);
    match camera_anchor {
        Some(at_id) => (at_id, id),
        None => (id, 0),
    }
}

/// A new noted shot in the first free entry, unless the same shot of the same cutscene is noted already.
fn shot_add(entry: Shot) {
    for i in 0..MAX {
        let e = STATE.shots.at(i);
        if e.used != 0
            && e.shot == entry.shot
            && e.cutscene == entry.cutscene
            && e.cutscene_id == entry.cutscene_id
        {
            return;
        }
    }
    let Some(free) = (0..MAX).find(|&i| STATE.shots.at(i).used == 0) else {
        STATE.full.bump();
        return;
    };
    STATE.shots.set_at(free, entry);
    STATE.adds.bump();
}
