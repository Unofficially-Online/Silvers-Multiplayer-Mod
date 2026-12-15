//! Read the other figures once per simulation step, retaining the last sample for render-only frames.
use x4::{Address, math};

use super::state::Previous;
use super::types::{CARRY, CYCLE, FLOOR_SPEED, FOLLOW, Item, LIFT_MAX, OBSERVE, SLOTS, SNAP_ANGLE, SNAP_M};
use super::{c_api, control_arm, players_read, rooms_compute, x4_needs};

/// Take the live identity, parent and full pose in order, retaining partial writes on failure.
fn figure(item: &Item, id: u64, bank: u32) -> bool {
    let object = c_api::live(id);
    if object.is_null() {
        c_api::bump_dead();
        return false;
    }
    if !c_api::npc(object) {
        c_api::bump_not_npc();
        return false;
    }
    let view = c_api::view_cache(object, bank);
    if !c_api::read_parent(view, item)
        || item.parent.get().is_null()
        || !c_api::read_block(view.offset(x4_needs::BLOCK), item)
        || item.block.get().is_null()
        || item.block.get().value() & 15 != 0
        || !c_api::read_pose(item)
        || !c_api::finite(&item.pose.get())
    {
        c_api::bump_no_block();
        return false;
    }
    item.object.set(object);
    item.id.set(id);
    item.tick.set(c_api::issued());
    item.valid.set(1);
    c_api::bump_sampled();
    true
}

/// Estimate the floor only while settled and the lift only relative to a floor in this room.
fn height(slot: u32, room: Address, item: &Item, y: f32) {
    let (ground, speed) = players_read::ground(slot).unwrap_or((-1, 0.0));
    let y = f64::from(y);
    item.ground.set(ground);
    if ground == 1 {
        if f64::from(speed.abs()) < FLOOR_SPEED {
            c_api::set_floor(slot, y);
            c_api::set_floor_room(slot, room);
            c_api::bump_floors();
        }
    } else if ground == 0 {
        c_api::bump_airborne();
        if c_api::floor_room(slot) != room {
            c_api::bump_no_floor();
            return;
        }
        let lift = y - c_api::floor(slot);
        if lift > LIFT_MAX {
            c_api::bump_lift_wild();
        } else if lift > 0.0 {
            item.lift.set(lift);
        }
    }
}

/// A discontinuity suppresses extrapolation without losing this step's coordinates.
fn place_motion(item: &Item, was: &Previous) {
    item.place_d.set_at(0, item.place.at(0) - was.place[0]);
    item.place_d.set_at(1, item.place.at(1) - was.place[1]);
    item.place_d.set_at(2, rooms_compute::wrap(item.place.at(2) - was.place[2]));
    item.place_dy.set(item.place_y.get() - was.place_y);
    if math::hypot(item.place_d.at(0), item.place_d.at(1)) > SNAP_M
        || item.place_d.at(2).abs() > SNAP_ANGLE
        || item.place_dy.get().abs() > SNAP_M
    {
        c_api::bump_place_snaps();
    } else {
        item.place_motion.set(1);
    }
}

/// Test continuity in the player's room independently of changes to the named figure.
fn player(slot: u32, bank: u32, item: &Item, was: &Previous) {
    item.place_motion.set(0);
    item.place_ok.set(0);
    item.place_room.set(Address::NULL);
    item.ground.set(-1);
    item.lift_d.set(0.0);
    item.lift.set(0.0);
    if !matches!(c_api::mode(), FOLLOW | CARRY | CYCLE) {
        return;
    }
    let Some(place) = players_read::place(slot) else {
        return;
    };
    let room = players_read::room(slot);
    let same = !room.is_null() && room == item.parent.get();
    let there = if same {
        rooms_compute::ride(slot, room, bank, place)
    } else if let Some(converted) = rooms_compute::across(room, item.parent.get(), bank, &place) {
        converted
    } else {
        c_api::bump_place_other_room();
        return;
    };
    let consecutive =
        was.valid && was.place_ok && was.room == room && was.tick.wrapping_add(1) == c_api::issued();
    if !same {
        c_api::bump_place_across();
    }
    item.place_ok.set(1);
    item.place_room.set(room);
    item.place.set_at(0, f64::from(there[0]));
    item.place.set_at(1, f64::from(there[2]));
    item.place.set_at(2, f64::from(rooms_compute::yaw(&there)));
    item.place_y.set(f64::from(there[1]));
    item.place_dy.set(0.0);
    c_api::bump_places();
    if consecutive {
        place_motion(item, was);
    }
    height(slot, room, item, place[1]);
    if consecutive {
        item.lift_d.set(item.lift.get() - was.lift);
    }
}

/// Measure figure motion only for a changed pose of the same object under the same parent.
fn motion(item: &Item, was: &Previous, id: u64) {
    if !was.valid
        || was.object != item.object.get()
        || was.id != id
        || was.tick.wrapping_add(1) != c_api::issued()
    {
        c_api::bump_first();
        return;
    }
    if was.parent != item.parent.get() {
        c_api::bump_reparented();
        return;
    }
    if was.pose.map(f32::to_bits) == item.pose.get().map(f32::to_bits) {
        c_api::bump_still();
        return;
    }
    let from = c_api::pose(&was.pose);
    let to = c_api::pose(&item.pose.get());
    c_api::measure_motion(&from, &to, item);
    if c_api::norm(&item.dp.get()) > SNAP_M || c_api::norm(&item.w.get()) > SNAP_ANGLE {
        item.snap.set(1);
        c_api::bump_snaps();
    } else {
        item.motion.set(1);
        c_api::bump_moved();
    }
}

/// Open a draw window even when this is a render-only frame or the bank cannot be sampled.
pub fn sample() {
    c_api::set_window(0);
    if c_api::armed() == 0 || c_api::active_interlocked() == 0 || c_api::session_active() == 0 {
        return;
    }
    c_api::set_window(1);
    c_api::set_offset(if c_api::display_window() != 0 { c_api::world_offset() } else { 0.0 });
    super::pivot::sample();
    if c_api::mode() == CYCLE {
        c_api::set_walk_on(i32::from(control_arm::now() != OBSERVE));
    }
    if c_api::frame_open() != 0 {
        return;
    }
    let Some(bank) = c_api::read_bank() else {
        for k in 0..=SLOTS {
            c_api::item(k).valid.set(0);
        }
        return;
    };
    c_api::bump_samples();
    let own = control_arm::own();
    for k in 1..=SLOTS {
        let item = c_api::item(k);
        let was = Previous::read(item);
        let id = c_api::figure_id(k);
        item.snap.set(0);
        item.motion.set(0);
        item.valid.set(0);
        if id == 0 || k == own || !figure(item, id, bank) {
            continue;
        }
        player(k, bank, item, &was);
        motion(item, &was, id);
    }
}
