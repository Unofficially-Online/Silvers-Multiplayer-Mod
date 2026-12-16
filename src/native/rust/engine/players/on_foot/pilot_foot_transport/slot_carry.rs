//! Slot k's carry inside X4's transporter handler: the same transforms X4 takes, then the upward pointer to the
//! target's room and X4's own room handler, in the slot's scope. A carry that cannot be made leaves the player where
//! it is.
use x4::data::{component, connection, first_person_controller};
use x4::guard::{Filter, catch};
use x4::{Address, CText};

use super::c_api;
use super::place_compute::place;
use super::room_find::room_of;
use super::types::Matrix;

/// What a carry did (the counter it bumps).
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Outcome {
    /// It could not be made (pftr_skipped).
    Skipped,
    /// The player was carried (pftr_carried).
    Carried,
    /// The player does not stand on the source transporter, so X4 would carry nobody either (pftr_idle).
    Idle,
}

/// As X4's 0x445fc0 asks: the part under the player is in the source connection's group and has the transporter
/// tag; None when a read fails (C's return 0), Some(false) when it does not stand there (C's return 2).
fn stands_on(k: u32, from_connection: Address) -> Option<bool> {
    let fpc = c_api::walking_fpc(k);
    if fpc.is_null() || from_connection.is_null() {
        return None;
    }
    let part = fpc.offset(first_person_controller::FLOOR_PART).read::<usize>().filter(|&p| p != 0)?;
    let under = Address::new(part).offset(component::CONNECTION).read::<usize>().filter(|&u| u != 0)?;
    let under = Address::new(under);
    let group = under.offset(connection::proposed::GROUP).read::<i32>()?;
    let want = from_connection.offset(connection::proposed::GROUP).read::<i32>()?;
    let tags = under.offset(connection::proposed::FLAGS).read::<u64>()?;
    Some(group == want && tags & connection::proposed::TAG_TRANSPORTER != 0)
}

/// Whether slot k may be carried at all: X4's functions set, the slot walking, alive, its ship not dying, both
/// transporters given and the clock answering; the clock's time when so (C's second refusal list, in its order).
fn may_carry(k: u32, from: Address, to: Address, target: Address) -> Option<f64> {
    let mut now = 0.0;
    let refused = !c_api::functions_set()
        || c_api::walking_fpc(k).is_null()
        || c_api::slot_walking(k) == 0
        || (c_api::body_mask() >> (k - 1)) & 1 != 0
        || c_api::slot_dead(k) != 0
        || c_api::slot_ship_dying(k) != 0
        || from.is_null()
        || to.is_null()
        || target.is_null()
        || c_api::effects_set() == 0
        || c_api::time_set() == 0
        || c_api::time_now(&mut now) == 0;
    (!refused).then_some(now)
}

/// Whether the target room can be walked into: alive and in the universe (read guarded; a failed read refuses).
fn room_open(room: Address) -> bool {
    room.offset(component::LIFECYCLE).read::<u8>().is_some_and(|life| life == 0)
        && room.offset(component::IN_UNIVERSE.offset).read::<u8>().is_some_and(|placed| placed != 0)
}

/// The source and target order matters. Both effects end before either booth is unlocked.
fn finish_pair<T: Copy>([from, source, to, target]: [T; 4], mut effect: impl FnMut(bool, T, T)) {
    for unlock in [false, true] {
        effect(unlock, from, source);
        effect(unlock, to, target);
    }
}

/// End both effects on the walking player, including a player who left the source.
pub fn end_effects(player: Address, ends: [Address; 4]) {
    finish_pair(ends, |unlock, pad, link| {
        if unlock {
            c_api::unlock(player, pad, link);
        } else {
            c_api::deactivate(player, pad, link);
        }
    });
}

/// The transforms and the move, all under ONE access-violation guard as in C: true when nothing faulted.
fn carry_moves(k: u32, ends: [Address; 4], rooms: [Address; 2], now: f64, time: f64, ride: bool) -> bool {
    let [from, from_connection, to, to_connection] = ends;
    let [room_from, room_to] = rooms;
    let mut pad_from = Matrix::identity();
    let mut pad_to = Matrix::identity();
    let mut entity = Matrix::identity();
    let mut placed = Matrix::identity();
    catch(Filter::AccessViolation, || {
        let player = c_api::slot_player(k);
        end_effects(player, ends);
        c_api::departure_rest(player, from, from_connection);
        c_api::rest(player, from, from_connection);
        c_api::rest(player, to, to_connection);
        if !ride {
            return;
        }
        c_api::connection(from, &mut pad_from, from_connection, now);
        c_api::relative_to(from, &mut pad_from, time, room_from);
        c_api::connection(to, &mut pad_to, to_connection, now);
        c_api::relative_to(to, &mut pad_to, time, room_to);
        c_api::relative_to(c_api::slot_player(k), &mut entity, now, room_from);
        placed.m = place(&entity.m, &pad_from.m, &pad_to.m);
        c_api::slot_player(k).offset(component::PARENT.offset).store_plain::<usize>(room_to.value());
        let walk_room = if room_to == c_api::slot_room(k) { Address::NULL } else { room_to };
        c_api::set_slot_walk_room(k, walk_room);
        // X4's own: the player is in that room, so the place and the events.
        c_api::room_handler(c_api::slot_player(k), time, room_to, &mut placed);
    })
    .is_ok()
}

/// Slot k's carry from the transporter `from` to `to` (pftr_slot_carry).
pub fn slot_carry(k: u32, ends: [Address; 4], time: f64) -> Outcome {
    let [from, from_connection, to, target] = ends;
    let Some(ride) = stands_on(k, from_connection) else { return Outcome::Skipped };
    let Some(now) = may_carry(k, from, to, target) else { return Outcome::Skipped };
    let (room_from, room_to) = (room_of(from), room_of(to));
    if room_from.is_null() || room_to.is_null() {
        return Outcome::Skipped;
    }
    let Some(parent) =
        c_api::slot_player(k).offset(component::PARENT.offset).read::<usize>().map(Address::new)
    else {
        return Outcome::Skipped;
    };
    if parent != c_api::slot_at(k) || (ride && parent != room_from) || !room_open(room_to) {
        return Outcome::Skipped;
    }
    let own = c_api::scope_slot() == k;
    if !own && (c_api::scope_slot() != 0 || c_api::slot_enter(k) == 0) {
        return Outcome::Skipped;
    }
    let moved = carry_moves(k, ends, [room_from, room_to], now, time, ride);
    if !own && c_api::slot_leave(k) == 0 {
        c_api::slot_async(CText::of(c"travel_leave"));
    }
    if !moved {
        c_api::slot_async(CText::of(c"travel_fault"));
        return Outcome::Skipped;
    }
    if !ride {
        return Outcome::Idle;
    }
    c_api::room_notice(k, parent, room_to);
    Outcome::Carried
}

#[cfg(test)]
/// The engine consumes an ordered pair of calls for each operation.
mod tests {
    /// Each pad is always paired with its own connection.
    #[test]
    fn unlock_after_deactivation() {
        let mut calls = [(false, 0, 0); 4];
        let mut i = 0;
        super::finish_pair([1, 2, 3, 4], |op, pad, link| {
            calls[i] = (op, pad, link);
            i += 1;
        });
        assert_eq!(calls, [(false, 1, 2), (false, 3, 4), (true, 1, 2), (true, 3, 4)]);
    }
}
