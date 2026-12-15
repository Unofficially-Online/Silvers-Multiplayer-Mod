//! Build a fresh index while the previous sample remains available for identity checks.
use x4::{Address, math};

use super::state::bump;
use super::types::{FAR, FAR_M, HASH, HASH_BITS, ITEMS, Object, Pose, SHOT, TRACK};
use super::{c_api as c, motion, view};

/// Probe from the aligned pointer's multiplicative hash, wrapping at the bank edge.
fn slots(object: Address) -> impl Iterator<Item = u32> {
    let key = (object.value() as u64 >> 4).wrapping_mul(0x9e37_79b9_7f4a_7c15);
    let first = (key >> (64 - HASH_BITS)) as u32;
    (0..HASH).map(move |i| (first + i) & (HASH - 1))
}

/// An empty slot ends the search. Occupied slots contain one-based object numbers.
fn lookup(generation: u32, object: Address) -> Option<&'static Object> {
    for slot in slots(object) {
        let index = c::hash(generation, slot).checked_sub(1)?;
        let found = c::object(generation, index);
        if found.object.get() == object {
            return Some(found);
        }
    }
    None
}

/// Set up a newly read pose before checking this object's previous identity.
fn prepare(item: &Object, object: Address, parent: Address, cat: u32, basis: Option<&Pose>) {
    item.object.set(object);
    item.parent.set(parent);
    item.cat.set(cat as u8);
    item.moving.set(0);
    item.turning.set(0);
    item.tracked.set(0);
    item.drawn_valid.set(0);
    item.drawn_seq.set(0);
    item.dist.set(0.0);
    item.step_m.set(0.0);
    item.step_rad.set(0.0);
    item.dp.set([0.0; 3]);
    if let Some(pose) = basis {
        let raw = item.sim.get();
        let point = motion::sector(core::array::from_fn(|i| f64::from(raw[i])), pose);
        item.dist.set(math::sqrt(motion::distance2(point, c::camera().sector.get())));
    }
}

/// Only the same runtime ID in the same parent can inherit a previous draw.
fn inherit(item: &Object, previous: &Object) {
    if previous.id.get() != item.id.get() {
        return;
    }
    if previous.parent.get() != item.parent.get() {
        bump(&c::reparented);
        return;
    }
    item.drawn.set(previous.drawn.get());
    item.drawn_valid.set(previous.drawn_valid.get());
    item.drawn_seq.set(previous.drawn_seq.get());
    if previous.tracked.get() == 0 && previous.moving.get() == 0 && previous.turning.get() == 0 {
        item.drawn.set(previous.sim.get());
        item.drawn_valid.set(1);
        item.drawn_seq.set(c::seq.get());
    }
    let old = previous.sim.get();
    let new = item.sim.get();
    if !motion::same_bits(&old, &new) {
        let step = motion::step(&view::transform(&old), &view::transform(&new));
        item.dp.set(step.dp);
        item.step_m.set(step.metres);
        item.step_rad.set(step.radians);
        item.moving.set(u8::from(step.moving));
        item.turning.set(u8::from(step.turning));
    }
}

/// Accumulate objects in visit order. Publish the generation only after all three passes.
pub struct Sample {
    /// Generation under construction.
    next: u32,
    /// Number of published slots in the new index.
    count: u32,
}

impl Sample {
    /// Leave the last completed sample intact until publication.
    pub fn begin() -> Self {
        let next = c::generation.get() ^ 1;
        c::clear_hash(next);
        c::clear_tracked();
        Self { next, count: 0 }
    }

    /// Read first, then reject duplicates. A failed read does not consume the slot.
    pub fn add(&mut self, object: Address, expected: Address, cat: u32, basis: Option<&Pose>) {
        if object.is_null() {
            return;
        }
        if self.count >= ITEMS {
            bump(&c::capped);
            return;
        }
        let item = c::object(self.next, self.count);
        let Some(parent) = view::populate(item, object, expected) else { return };
        if lookup(self.next, object).is_some() {
            return;
        }
        prepare(item, object, parent, cat, basis);
        if c::valid.get() != 0
            && let Some(old) = lookup(c::generation.get(), object)
        {
            inherit(item, old);
        }
        if (item.moving.get() != 0 || item.turning.get() != 0)
            && c::tracked(cat) < TRACK
            && (!matches!(cat, FAR | SHOT) || (item.dist.get() > 0.0 && item.dist.get() < FAR_M))
        {
            item.tracked.set(1);
            c::track(cat);
        }
        let slot = slots(object).find(|&h| c::hash(self.next, h) == 0).expect("hash larger than sample");
        c::put_hash(self.next, slot, self.count + 1);
        self.count += 1;
    }

    /// Expose the count before switching generations and recording the current step number.
    pub fn publish(self) {
        c::set_count(self.next, self.count);
        c::generation.set(self.next);
        c::valid.set(1);
        c::tick.set(c::issued());
        if self.count > c::objects_max.get() {
            c::objects_max.set(self.count);
        }
    }
}
