//! Follow displaced components through the sampled camera chain.
use x4::Address;

use super::c_api::Entries;
use super::state::bump;
use super::types::{CHAIN, Pose, RawPose};
use super::{blocks_apply, c_api as c, pose_compute as pose, x4_needs as x};

/// Return the presented transform only when the drawn component still has the expected parent.
fn drawn(entries: &Entries, i: usize, bank: u32) -> Option<Pose> {
    let key = entries.key(i);
    if key.is_null() {
        return None;
    }
    let shown = c::drawn(key, bank)?;
    let parent = c::pointer(x::cache(key, bank))?;
    (parent == entries.key(i + 1)).then(|| pose::decode(&shown))
}

/// Write each ancestor as it is reached. A singular matrix leaves earlier outputs intact.
pub fn above(
    entries: &Entries,
    count: usize,
    first: usize,
    mut current: Pose,
    bank: u32,
    mut write: impl FnMut(usize, Pose),
) -> Option<i32> {
    let mut carried = 0;
    for i in first + 1..count {
        write(i, current);
        if i + 1 == count {
            break;
        }
        let sampled = entries.pose(i);
        if let Some(presented) = drawn(entries, i, bank) {
            current = pose::compose(current, presented);
            carried += 1;
        } else {
            let delta = pose::compose(current, pose::inverse(sampled)?);
            current = pose::compose(delta, entries.pose(i + 1));
        }
    }
    let delta = pose::compose(current, pose::inverse(entries.pose(count - 1))?);
    write(0, pose::compose(delta, entries.pose(0)));
    if carried != 0 {
        bump(&c::chain_carried);
    }
    Some(carried)
}

/// Compare the pointer and every byte against the chain sampled at the step.
fn changed(i: usize, key: Address) -> Option<RawPose> {
    let view = x::cache(key, c::selected_bank.get());
    let block = c::non_null(view.offset(x::BLOCK))?;
    let shown = c::sample_pose(block)?;
    let camera = c::camera();
    if block == camera.chain_block.at(i) && blocks_apply::same(&shown, &camera.chain_pose.at(i)) {
        return None;
    }
    Some(shown)
}

/// Resolve the transform of a changed link, keeping the parent in the sampled frame.
fn displaced(i: usize, shown: &RawPose, motion: Pose) -> Option<Pose> {
    if c::camera().chain_parent.at(i) != c::key(i + 1) || !pose::finite(shown) {
        return None;
    }
    let source = pose::decode(&c::raw(i));
    let parent = pose::decode(&c::raw(i + 1));
    let drawn = pose::decode(shown);
    let inverse = pose::inverse(parent)?;
    let moved = pose::compose(motion, source);
    Some(pose::compose(pose::compose(moved, drawn), inverse))
}

/// Select the first valid displaced member, skipping singular or reparented candidates.
pub fn first(count: usize, camera: Pose, walk: Pose) -> (usize, Pose) {
    for i in 1..count - 1 {
        if c::camera().chain_ok.at(i) == 0 {
            continue;
        }
        let Some(shown) = changed(i, c::key(i)) else {
            continue;
        };
        let motion = if i >= 2 { walk } else { camera };
        if let Some(transform) = displaced(i, &shown, motion) {
            bump(&c::chain);
            return (i, transform);
        }
        bump(&c::chain_parent);
    }
    (0, walk)
}

/// Carry higher displaced links when possible, falling back to the first one's delta on failure.
pub fn carry(count: usize, first: usize, delta: Pose) -> Option<[Pose; CHAIN]> {
    if first == 0 {
        return None;
    }
    let entries = c::sampled_entries();
    let next = pose::compose(delta, entries.pose(first + 1));
    let mut result = [Pose::default(); CHAIN];
    match above(&entries, count, first, next, c::selected_bank.get(), |i, pose| result[i] = pose) {
        None => {
            bump(&c::chain_parent);
            None
        }
        Some(0) => None,
        Some(_) => Some(result),
    }
}
