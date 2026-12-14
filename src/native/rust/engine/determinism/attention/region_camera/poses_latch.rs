//! The view points' pose copy for the pass threads (C's rc_pose_latch and rc_pose_reset; determinism/physics/
//! mass_traffic's mt_pose_release says why): at its frame's end the MoveWorker copies each latched view point's
//! transform in every object of its +0x70 chain (each relative to that link, not link to link). Two copies: the latch
//! writes the one not published, then publishes it. Writer: the MoveWorker, or the joiner's thread with the
//! MoveWorker parked and no pass running; readers: the pass threads (pose_resolve.rs). The writer reuses the copy
//! published two latches ago: safe only because a latch skips while a pass runs, as in C.
use core::sync::atomic::fence;

use x4::data::component;
use x4::{Address, Ordering, os};

use super::c_api::{
    count_pose_latches, count_pose_skips, installed, issued_tick, view_count, view_id, view_latched,
    view_point_object,
};
use super::state::STATE;
use super::transform_get::{IDENTITY, thread_time, transform_x4};
use super::types::{POSE_DEPTH, STANDINS};
use super::world_watch::world_gone;

/// One latched view point (C's rc_pose_entry): its chain from itself up, and its transform in each link.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct PoseEntry {
    /// The view point.
    pub object: Address,
    /// Its runtime ID when latched (an entry answers only while the object still has it).
    pub id: u64,
    /// Links in `chain`.
    pub n: u32,
    /// The view point, then its parents (+0x70), at most POSE_DEPTH.
    pub chain: [Address; POSE_DEPTH],
    /// The view point's transform in each link (the identity in itself).
    pub m: [[f32; 16]; POSE_DEPTH],
}

/// One copy (C's rc_pose_copy).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct PoseCopy {
    /// The MoveWorker's game time at the latch.
    pub time: f64,
    /// The tick issued at the latch.
    pub tick: u64,
    /// Entries in `e`.
    pub count: u32,
    /// The latched view points, each once.
    pub e: [PoseEntry; STANDINS],
}

impl PoseEntry {
    /// An empty entry (C's zeroed copy).
    const ZERO: PoseEntry = PoseEntry {
        object: Address::NULL,
        id: 0,
        n: 0,
        chain: [Address::NULL; POSE_DEPTH],
        m: [[0.0; 16]; POSE_DEPTH],
    };
}

impl PoseCopy {
    /// An empty copy (C's zeroed rc_poses).
    pub const ZERO: PoseCopy = PoseCopy { time: 0.0, tick: 0, count: 0, e: [PoseEntry::ZERO; STANDINS] };
}

/// The parent of `link` (+0x70) by a guarded read; None when unreadable.
pub fn parent_of(link: Address) -> Option<Address> {
    link.offset(component::PARENT.offset).read::<usize>().map(Address::new)
}

/// Copies the latched view points' chains into the copy not published and publishes it (C's rc_pose_latch); false
/// without an installed world; `worker`: the MoveWorker (it always asks X4); `running`: a pass runs, no copy.
pub fn latch(worker: bool, running: bool) -> bool {
    if installed() == 0 || world_gone() {
        return false; // the world went: its view points too
    }
    if running {
        count_pose_skips();
        return false;
    }
    if worker {
        STATE.pose_thread.store(os::thread_id(), Ordering::SeqCst);
    }
    let published = STATE.pose_side.load(Ordering::SeqCst);
    let side = if published < 0 { 0 } else { published ^ 1 };
    let mut copy = STATE.poses.at(side as usize);
    copy.time = thread_time();
    copy.tick = issued_tick();
    copy.count = 0;
    let mut i = 0;
    while view_latched() != 0 && i < view_count() && (i as usize) < STANDINS {
        latch_point(&mut copy, i);
        i += 1;
    }
    STATE.poses.set_at(side as usize, copy);
    fence(Ordering::SeqCst); // C's MemoryBarrier before the publish
    STATE.pose_side.swap(side, Ordering::SeqCst);
    count_pose_latches();
    true
}

/// View point `i` into `copy` with its chain, unless its runtime ID changed or it is in the copy already.
fn latch_point(copy: &mut PoseCopy, i: u32) {
    let point = view_point_object(i);
    if point.is_null() {
        return;
    }
    let id = match point.offset(component::RUNTIME_ID.offset).read::<u64>() {
        Some(id) if id == view_id(i) => id,
        _ => return,
    };
    if copy.e[..copy.count as usize].iter().any(|entry| entry.object == point) {
        return;
    }
    let time = copy.time;
    let entry = &mut copy.e[copy.count as usize];
    copy.count += 1;
    entry.object = point;
    entry.id = id;
    entry.n = 0;
    let mut link = point;
    while !link.is_null() && (entry.n as usize) < POSE_DEPTH {
        let m = if link == point { IDENTITY } else { transform_x4(point, time, link).m };
        entry.chain[entry.n as usize] = link;
        entry.m[entry.n as usize] = m;
        entry.n += 1;
        match parent_of(link) {
            Some(parent) => link = parent,
            None => break,
        }
    }
}

/// No copy published (every ask to X4 again), no latch thread, both copies cleared (C's rc_pose_reset).
pub fn reset() {
    STATE.pose_side.swap(-1, Ordering::SeqCst);
    STATE.pose_thread.store(0, Ordering::SeqCst);
    STATE.poses.fill(PoseCopy::ZERO);
}
