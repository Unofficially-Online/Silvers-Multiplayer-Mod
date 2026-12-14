//! Shared bank operations for the predicted ship and for cameras attached to displaced objects.
use x4::{Address, image};

use super::c_api::{Attachment, Entries, Table};
use super::types::{BANK_BYTES, CHAIN, Pose, RawPose, SLOTS};
use super::{banks_read, c_api as c, chain_compute, pose_compute as pose, x4_needs as x};

/// Read the published bank only after the caller has checked the image.
pub fn published() -> Option<u32> {
    c::bank_at(image::address(x::VIEW_INDEX)).filter(|&bank| bank <= 1)
}

/// A displaced component and its presented local pose.
pub struct Link {
    /// Position below the first entry to update.
    pub first: usize,
    /// Transform to the displaced parent.
    pub shown: RawPose,
}

/// One camera bank before any of its poses have changed.
pub struct Bank {
    /// The header and original location needed for the restore.
    pub table: Table,
    /// Published bank used for this draw.
    pub index: u32,
    /// Original content of every occupied entry.
    bytes: [u8; BANK_BYTES],
}

impl Bank {
    /// Verify both the root and the first non-camera key in the complete snapshot.
    pub fn read(table: Table, index: u32) -> Option<Self> {
        let count = table.count as usize;
        let mut bytes = [0; BANK_BYTES];
        if !c::read_bytes(table.entries, &mut bytes[..count * x::ENTRY]) {
            return None;
        }
        let entries = Entries::of(&bytes);
        if !entries.key(0).is_null() || entries.key(1) != table.anchor {
            return None;
        }
        Some(Self { table, index, bytes })
    }

    /// View the original keys and poses without consulting the current engine table.
    pub fn entries(&self) -> Entries {
        Entries::of(&self.bytes)
    }

    /// Select the first predicted ship with an open slot, including slot zero.
    pub fn predicted(&self) -> Option<Link> {
        let entries = self.entries();
        for first in 1..self.table.count as usize - 1 {
            let key = entries.key(first);
            if let Some(slot) = (0..SLOTS).find(|&slot| c::predicts(slot, key) != 0) {
                return Some(Link { first, shown: c::predicted_pose(slot) });
            }
        }
        None
    }

    /// Check a component's current parent against the following key.
    pub fn parent_matches(&self, first: usize) -> bool {
        let entries = self.entries();
        let cache = x::cache(entries.key(first), self.index);
        c::pointer(cache).is_some_and(|parent| parent == entries.key(first + 1))
    }

    /// Check even the entries the presenter leaves in place.
    pub fn finite(&self) -> bool {
        let entries = self.entries();
        (0..self.table.count as usize).all(|i| pose::finite(&entries.raw(i)))
    }

    /// Convert the three transforms in the same order as the camera's parent checks.
    pub fn transforms(&self, link: &Link) -> Transforms {
        let entries = self.entries();
        Transforms {
            shown: pose::decode(&link.shown),
            source: entries.pose(link.first),
            parent: entries.pose(link.first + 1),
        }
    }

    /// Finish saving and marking the bank before publishing any of its poses.
    pub fn install(&self, target: Attachment, plan: &Plan, render: bool) {
        let count = self.table.count as usize;
        let entries = self.entries();
        for i in plan.written(count) {
            let mut raw = entries.raw(i);
            let source = pose::decode(&raw);
            let moved = match &plan.above {
                Some(above) => above[i],
                None => pose::compose(plan.delta, source),
            };
            target.save(i, raw);
            pose::encode(moved, &mut raw);
            target.stage(i, raw);
        }
        target.eye(render, self.table.camera);
        target.mark(&self.table, self.index, &self.bytes);
        for i in plan.written(count) {
            target.mark_pose(i);
        }
        for i in plan.written(count) {
            target.publish(self.table.entries, i);
        }
    }
}

/// The displaced link, its original pose and its sampled parent.
pub struct Transforms {
    /// Pose that the renderer will show for the displaced member.
    shown: Pose,
    /// Original pose at the member's position in the camera chain.
    source: Pose,
    /// Parent pose used as the reference when computing the displacement.
    parent: Pose,
}

impl Transforms {
    /// Invert the original parent before composing the presented one.
    pub fn motion(&self) -> Option<(Pose, Pose)> {
        let inverse = pose::inverse(self.parent)?;
        let next = pose::compose(self.source, self.shown);
        Some((next, pose::compose(next, inverse)))
    }
}

/// A complete set of displacements for the root and ancestors above a link.
pub struct Plan {
    /// Index of the displaced link whose own entry remains untouched.
    first: usize,
    /// Transform applied when no ancestor supplies a separate pose.
    delta: Pose,
    /// Recomputed camera and ancestor poses when the chain can carry the motion.
    above: Option<[Pose; CHAIN]>,
}

impl Plan {
    /// A failed carry rejects the entire camera, unlike the main display pass.
    pub fn new(bank: &Bank, first: usize, next: Pose, delta: Pose) -> Option<Self> {
        let mut poses = [Pose::default(); CHAIN];
        let carried = chain_compute::above(
            &bank.entries(),
            bank.table.count as usize,
            first,
            next,
            bank.index,
            |i, value| poses[i] = value,
        )?;
        Some(Self { first, delta, above: (carried != 0).then_some(poses) })
    }

    /// Leave entries one through the displaced member untouched.
    fn written(&self, count: usize) -> impl Iterator<Item = usize> {
        core::iter::once(0).chain(self.first + 1..count)
    }
}

/// Restore one camera only if its mark, vector and complete contents still match.
pub fn restore(target: Attachment) -> bool {
    if !banks_read::kept(target.saved_mark()) {
        return false;
    }
    let (first, count) = target.range();
    for i in core::iter::once(0).chain(first + 1..count) {
        target.restore(i);
    }
    true
}

/// A selected private block takes precedence over the ship predictor, even on a failed read.
pub fn drawn(object: Address, bank: u32) -> Option<RawPose> {
    if c::open() != 0 && bank == c::selected_bank.get() {
        let slot = x::cache(object, bank).offset(x::BLOCK);
        let mut i = 0;
        while i < c::swap_count.get() {
            let swap = c::swap(i);
            if swap.slot.get() == slot {
                if c::pointer(slot)? != swap.mine.get() {
                    return None;
                }
                return Some(swap.mine.get().load_plain());
            }
            i += 1;
        }
    }
    let mut slot = 0;
    while c::predictor_open() != 0 && slot < SLOTS {
        if c::predicts(slot, object) != 0 {
            return Some(c::predicted_pose(slot));
        }
        slot += 1;
    }
    None
}
