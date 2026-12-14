//! A transform answered from the view points' pose copy (C's rc_pose_of, rc_pose_up and rc_pose_answer): on a pass
//! thread an ask whose chains hold a latched view point is answered from the MoveWorker's copy, composed in the
//! common frame of the two chains (at most POSE_DEPTH each), so every client sees the same pose whatever the threads'
//! timing. The MoveWorker and the UI thread always ask X4. The copy is taken at its latch's time and answers any
//! asked time (counted, not corrected), as the C. Reads only the published copy, one field at a time.
use x4::data::component;
use x4::{Address, Ordering, os};

use super::c_api::{
    count_pose_composed, count_pose_hits, count_pose_native, count_pose_other_time, count_pose_stale,
    ui_thread,
};
use super::poses_latch::parent_of;
use super::state::STATE;
use super::transform_compute::{forward, relative};
use super::transform_get::{IDENTITY, transform_x4};
use super::types::POSE_DEPTH;

/// The entry of `object` in copy `side` while the object keeps the runtime ID it was latched with (C's rc_pose_of).
fn entry_of(side: usize, object: Address) -> Option<usize> {
    let (i, id) = STATE.poses.with_mut(|copies| {
        let copy = &copies[side];
        copy.e[..copy.count as usize]
            .iter()
            .position(|entry| entry.object == object)
            .map(|i| (i, copy.e[i].id))
    })?;
    (object.offset(component::RUNTIME_ID.offset).read::<u64>() == Some(id)).then_some(i)
}

/// Entry `i`'s chain of copy `side`: its link count and links.
fn chain_of(side: usize, i: usize) -> (usize, [Address; POSE_DEPTH]) {
    STATE.poses.with_mut(|copies| (copies[side].e[i].n as usize, copies[side].e[i].chain))
}

/// Entry `i`'s transform in its link `j` of copy `side`.
fn matrix_of(side: usize, i: usize, j: usize) -> [f32; 16] {
    STATE.poses.with_mut(|copies| copies[side].e[i].m[j])
}

/// `object` in `top` through the first latched view point above it, else X4's (C's rc_pose_up); None: `top` is not
/// on that view point's chain in the copy (a parent changed since the latch) or a parent was unreadable.
fn up(side: usize, object: Address, time: f64, top: Address) -> Option<[f32; 16]> {
    if object == top {
        return Some(IDENTITY);
    }
    let mut entry = None;
    let mut v = object;
    let mut depth = 0;
    while !v.is_null() && v != top && depth < POSE_DEPTH {
        entry = entry_of(side, v);
        if entry.is_some() {
            break;
        }
        v = parent_of(v)?;
        depth += 1;
    }
    let Some(i) = entry else {
        return (v == top).then(|| transform_x4(object, time, top).m);
    };
    let (n, chain) = chain_of(side, i);
    let j = chain[..n].iter().position(|&link| link == top)?;
    if v == object {
        return Some(matrix_of(side, i, j));
    }
    let lower = transform_x4(object, time, v);
    Some(forward(&lower.m, &matrix_of(side, i, j)))
}

/// A view point of copy `side` among `links`, looked up in order until one is found.
fn any_view(side: usize, links: &[Address]) -> bool {
    links.iter().any(|&link| entry_of(side, link).is_some())
}

/// `object` in `ancestor` from the copy (C's rc_pose_answer); None: ask X4 (no copy published, the MoveWorker's or
/// the UI thread, no view point on the chains read, no common frame, or a stale copy).
pub fn answer(object: Address, time: f64, ancestor: Address) -> Option<[f32; 16]> {
    let side = STATE.pose_side.load(Ordering::SeqCst);
    if side < 0 || object.is_null() || ancestor.is_null() || object == ancestor {
        return None;
    }
    let thread = os::thread_id();
    if thread == STATE.pose_thread.load(Ordering::SeqCst) || thread == ui_thread() {
        return None;
    }
    let side = side as usize;
    if STATE.poses.with_mut(|copies| copies[side].count) == 0 {
        return None;
    }
    let mut mine = [Address::NULL; POSE_DEPTH];
    let mut n = 0;
    let mut link = object;
    while !link.is_null() && n < POSE_DEPTH {
        mine[n] = link;
        n += 1;
        match parent_of(link) {
            Some(parent) => link = parent,
            None => break,
        }
    }
    let mut common = None;
    let mut view = false;
    let mut link = ancestor;
    let mut depth = 0;
    while !link.is_null() && depth < POSE_DEPTH {
        if let Some(below) = mine[..n].iter().position(|&own| own == link) {
            common = Some((link, below));
            break;
        }
        view |= entry_of(side, link).is_some();
        match parent_of(link) {
            Some(parent) => link = parent,
            None => break,
        }
        depth += 1;
    }
    let Some((common, below)) = common else {
        if view || any_view(side, &mine[..n]) {
            count_pose_native(); // no common frame on the chains read: X4's answer
        }
        return None;
    };
    if !view && !any_view(side, &mine[..below]) {
        return None;
    }
    let Some(ta) = up(side, object, time, common) else {
        count_pose_stale();
        return None;
    };
    let tb = if common == ancestor {
        None
    } else {
        let Some(tb) = up(side, ancestor, time, common) else {
            count_pose_stale();
            return None;
        };
        Some(tb)
    };
    if time != STATE.poses.with_mut(|copies| copies[side].time) {
        count_pose_other_time();
    }
    match tb {
        None => {
            count_pose_hits();
            Some(ta)
        }
        Some(tb) => {
            count_pose_composed();
            Some(relative(&ta, &tb))
        }
    }
}
