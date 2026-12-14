//! Every player's highway frame (C's rc_hw_highway_of, rc_hw_follow, rc_hw_others): X4's UniverseFrameUpdate sets
//! the spline parameter of the highway the camera's controllable rides (0x9fe2e0..0x9fe402, pinned); with view
//! points in two Sectors the same block runs first for each further stand-in's controllable: its class-0x33 ancestor
//! from its parent up (attention 8 or more), its controller's pose at the thread's game time, the pose's z clamped
//! to 0..1 as X4 does (min against 1, then max against 0, a NaN kept), and X4's setter. A simulation float (the
//! spline parameter of player k's highway). The frame thread; the object walk reads guarded (as C's read_local).
use x4::Address;
use x4::data::{class_id, component, highway, positional};

use super::super::c_api::{call_hw_set, call_pose_at, hw_others_asked_count, hw_others_set_count, now_test};
use super::super::controllable_resolve::controllable_of;
use super::super::slots_locate::{k_manager_camera, manager2_camera};
use super::super::standin_answers_get::is_class;
use super::super::state::STATE;
use super::super::transform_get::{IDENTITY, thread_time};
use super::super::types::STANDINS;
use super::super::world_watch::standin;
use super::highway_rows_log::{note, param};

/// The least attention of a highway whose frame is set.
const MIN_ATTENTION: i32 = 8;
/// The controller's vtable slot 6 (+0x30): its pose at a time (controller, PosRot out, time, 1); no fact names it.
const POSE_AT_SLOT: usize = 0x30;
/// The frame row's site.
const FRAME_SITE: u32 = 2;

/// A PosRot buffer of 32 floats, 16-aligned as C's `__attribute__((aligned(16))) float pose[32]`.
#[repr(C, align(16))]
pub struct PoseBuffer {
    /// The pose: translation 0..3, the rotation's rows after it.
    pub m: [f32; 32],
}

/// The parent of `object` (+0x70), read guarded; None when unreadable.
fn parent_of(object: Address) -> Option<Address> {
    object.offset(component::PARENT.offset).read::<usize>().map(Address::new)
}

/// The highway `controllable` rides: its first class-0x33 ancestor from its parent up, when that highway's
/// attention is 8 or more; NULL otherwise (or when a read fails).
pub fn highway_of(controllable: Address) -> Address {
    if controllable.is_null() {
        return Address::NULL;
    }
    let Some(mut at) = parent_of(controllable) else {
        return Address::NULL;
    };
    while !at.is_null() && !is_class(at, class_id::proposed::HIGHWAY) {
        match parent_of(at) {
            Some(next) => at = next,
            None => return Address::NULL,
        }
    }
    if at.is_null() {
        return Address::NULL;
    }
    match at.offset(component::ATTENTION.offset).read::<i32>() {
        Some(attention) if attention >= MIN_ATTENTION => at,
        _ => Address::NULL,
    }
}

/// X4's highway block for one controllable on `highway`: false when its controller or the pose function is
/// missing or unreadable.
pub fn follow(controllable: Address, highway: Address) -> bool {
    let read_pointer = |at: Address| at.read::<usize>().filter(|&p| p != 0).map(Address::new);
    let Some(controller) = read_pointer(controllable.offset(positional::MOVEMENT_CONTROLLER)) else {
        return false;
    };
    let Some(vtable) = read_pointer(controller) else {
        return false;
    };
    let Some(pose_at) = read_pointer(vtable.offset(POSE_AT_SLOT)) else {
        return false;
    };
    let mut pose = PoseBuffer { m: [0.0; 32] };
    pose.m[..16].copy_from_slice(&IDENTITY);
    let now = now_test().unwrap_or_else(thread_time);
    call_pose_at(pose_at, controller, &mut pose, now);
    let z = pose.m[2];
    let below = if z.is_nan() || z <= 1.0 { z } else { 1.0 }; // C's !(z > 1) ? z : 1 (minss)
    let t = if below.is_nan() || below >= 0.0 { below } else { 0.0 }; // C's !(0 > below) ? below : 0 (maxss)
    let before = param(highway);
    call_hw_set(None, highway, t);
    let mut v = [t.to_bits(), 0, 0, 0];
    v[1..].copy_from_slice(&highway.offset(highway::SPLINE_POSITION).load_plain::<[u32; 3]>());
    note(FRAME_SITE, highway, before, v);
    true
}

/// Before X4's block sets view point 1's highway (`first` = its stand-in camera): the highways of the further
/// stand-ins' controllables, each once and none of them view point 1's.
pub fn others(first: Address) {
    let mut done = [Address::NULL; STANDINS];
    let mut n = 0;
    let own = highway_of(controllable_of(first)); // X4's block sets it next
    if !own.is_null() {
        done[n] = own;
        n += 1;
    }
    let count = 2u32.wrapping_add(STATE.more.load(x4::Ordering::SeqCst).cast_unsigned());
    let mut k = 1;
    while k < count && k < STANDINS as u32 {
        let camera = if k == 1 { standin(manager2_camera()) } else { standin(k_manager_camera(k)) };
        k += 1;
        if camera.is_null() {
            continue;
        }
        hw_others_asked_count();
        let controllable = controllable_of(camera);
        let highway = highway_of(controllable);
        if highway.is_null() || done[..n].iter().any(|seen| seen.value() == highway.value()) {
            continue;
        }
        done[n] = highway;
        n += 1;
        if follow(controllable, highway) {
            hw_others_set_count();
        }
    }
}
