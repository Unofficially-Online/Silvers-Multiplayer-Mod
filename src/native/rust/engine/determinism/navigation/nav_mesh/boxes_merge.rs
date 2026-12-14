//! Merge valid rebuilds for the front ID under the request-list lock.
use x4::Address;
use x4::data::{nav_mesh_cache as cache, nav_mesh_rebuild_node::proposed as node, std_list_node};
use x4::sync::X4Lock;

use super::types::MEMBERS;
use super::{c_api as c, x4_needs};

/// Only X and Z affect the tiles. Keep Y and both fourth components in the original vectors.
struct Bounds {
    /// Minimum X and Z coordinates.
    low: [f32; 2],
    /// Maximum X and Z coordinates.
    high: [f32; 2],
}

impl Bounds {
    /// Read the two vectors in the same order used by the worker.
    fn read(params: Address) -> Self {
        let e = params.load_plain::<[f32; 4]>();
        let centre = x4_needs::box_centre(params).load_plain::<[f32; 4]>();
        let x0 = centre[0] - e[0];
        let x1 = centre[0] + e[0];
        let z0 = centre[2] - e[2];
        let z1 = centre[2] + e[2];
        Self { low: [x0, z0], high: [x1, z1] }
    }

    /// Reject a reversed axis as well as a nonfinite endpoint.
    fn valid(&self) -> bool {
        self.low[0].is_finite()
            && self.high[0].is_finite()
            && self.low[1].is_finite()
            && self.high[1].is_finite()
            && self.low[0] <= self.high[0]
            && self.low[1] <= self.high[1]
    }

    /// Publish the individual box before extending the union. Equal values retain their original sign.
    fn include(&mut self, other: Self) {
        let m = c::members.get();
        c::members.set(m + 1);
        c::set_low(m, 0, other.low[0]);
        c::set_low(m, 1, other.low[1]);
        c::set_high(m, 0, other.high[0]);
        c::set_high(m, 1, other.high[1]);
        for axis in 0..2 {
            if other.low[axis] < self.low[axis] {
                self.low[axis] = other.low[axis];
            }
            if other.high[axis] > self.high[axis] {
                self.high[axis] = other.high[axis];
            }
        }
    }

    /// Add the margin after halving each span. Store extents before centre, preserving the other lanes.
    fn write(self, params: Address) {
        let mut extent = params.load_plain::<[f32; 4]>();
        let mut centre = x4_needs::box_centre(params).load_plain::<[f32; 4]>();
        let margin_x = (self.high[0] - self.low[0]) * 1e-6 + 1e-3;
        let margin_z = (self.high[1] - self.low[1]) * 1e-6 + 1e-3;
        centre[0] = (self.low[0] + self.high[0]) * 0.5;
        extent[0] = (self.high[0] - self.low[0]) * 0.5 + margin_x;
        centre[2] = (self.low[1] + self.high[1]) * 0.5;
        extent[2] = (self.high[1] - self.low[1]) * 0.5 + margin_z;
        params.store_plain(extent);
        x4_needs::box_centre(params).store_plain(centre);
    }
}

/// The first input writes through to the live build even if it is subsequently rejected.
pub fn first(params: Address) -> bool {
    let bounds = Bounds::read(params);
    c::set_low(0, 0, bounds.low[0]);
    c::set_high(0, 0, bounds.high[0]);
    c::set_low(0, 1, bounds.low[1]);
    c::set_high(0, 1, bounds.high[1]);
    bounds.valid()
}

/// Remove a consumed node before releasing the allocation back to the game.
fn unlink(cache: Address, current: Address, next: Address) {
    let previous = current.offset(std_list_node::PREV).load_plain::<Address>();
    previous.store_plain(next);
    next.offset(std_list_node::PREV).store_plain(previous);
    let count = cache.offset(cache::REBUILD_LIST_SIZE);
    count.store_plain(count.load_plain::<u64>().wrapping_sub(1));
    c::delete_node(current, node::SIZE as usize);
}

/// Visit entries after the front, retaining the successor before the delete callback.
fn collect(cache: Address, id: u64) -> (Bounds, u64) {
    let head = cache.offset(cache::REBUILD_LIST).load_plain::<Address>();
    let front = if head.is_null() { Address::NULL } else { head.load_plain::<Address>() };
    let mut union = Bounds { low: [c::low(0, 0), c::low(0, 1)], high: [c::high(0, 0), c::high(0, 1)] };
    let mut merged = 0;
    if !front.is_null() && front != head && front.offset(node::ID).load_plain::<u64>() == id {
        let mut current = front.load_plain::<Address>();
        while !current.is_null() && current != head {
            let next = current.load_plain::<Address>();
            if current.offset(node::ID).load_plain::<u64>() == id && c::members.get() < MEMBERS {
                let bounds = Bounds::read(current.offset(node::BOX));
                if bounds.valid() {
                    union.include(bounds);
                    unlink(cache, current, next);
                    merged += 1;
                }
            }
            current = next;
        }
    }
    (union, merged)
}

/// Rewrite the loop's own copy only after unlocking and only when another box was accepted.
pub fn coalesce(cache: Address, id: u64, params: Address) {
    c::members.set(0);
    if params.is_null() || !first(params) {
        return;
    }
    c::members.set(1);
    if c::model.get().coalesce == 0 {
        return;
    }
    let (bounds, count) = X4Lock::at(cache.offset(cache::REQUESTS_LOCK)).plain(|| collect(cache, id));
    if count != 0 {
        bounds.write(params);
        c::build_merged.set(count);
        c::merged.set(c::merged.get().wrapping_add(count));
        c::merges.set(c::merges.get().wrapping_add(1));
    }
}
