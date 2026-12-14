//! Route the renderer's writes according to which side of the pass should place traffic.
use x4::Address;

use super::c_api as c;
use super::views_apply::{ours, skip};

/// Count every call, but only record the ship and position when the placement will run.
pub fn place(call: u32, ship: Address, position: Address, pose: Address, parent: Address) {
    c::count_call(call);
    let own = ours();
    if skip(own) {
        c::count_place_skipped();
        return;
    }
    c::note_place(u32::from(own));
    if c::rows() != 0 && !ship.is_null() && !position.is_null() {
        c::position_row(ship, position, i32::from(own));
    }
    c::place(call, ship, position, pose, parent);
}

/// Keep collision filters on the same side as the placement.
pub fn filter(traffic: Address, ship: Address, now: f64, start: f64, end: f64, lane: Address) -> Address {
    c::count_call(c::FILTER);
    let own = ours();
    if skip(own) {
        c::count_filter_skipped();
        return Address::NULL;
    }
    c::note_filter(u32::from(own));
    c::filter(traffic, ship, now, start, end, lane)
}

/// Only the original render pass draws instances.
pub fn draw(args: [u64; 8]) {
    c::count_call(c::DRAW);
    if ours() {
        c::count_draw_skipped();
    } else {
        c::draw(args);
    }
}
