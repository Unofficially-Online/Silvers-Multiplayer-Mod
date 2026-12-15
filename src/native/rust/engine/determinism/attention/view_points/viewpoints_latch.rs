//! The latch: which objects are view points this step, the same on every PC. In step slot 6 of every admitted step:
//! with pilot slots each slot's ship (a dead slot seated in its spacesuit: that suit) in slot order, without the
//! slots left out (masked, nobody at it); without pilot slots X4's local player
//! object or the ship it sits in. When the set or a view point's zone changed, the chains of the old and new
//! view points are recomputed.
use x4::{CText, Component, Ordering};

use super::c_api;
use super::chains_refresh::{chain_refresh, class_find, sector_find, zone_find};
use super::phantoms_arm;
use super::state::STATE;
use super::types::*;
use x4::data::Universe;

// ---- Arming the sources (before the first step, on the frame thread) ----

/// gate.view_points_source(name): 'player' latches X4's player object, 'ship' the ship or station it occupies.
pub fn source_arm(name: Option<&[u8]>) -> bool {
    let mode = match name {
        Some(b"player") => SourceMode::PLAYER,
        Some(b"ship") => SourceMode::SHIP,
        _ => return false,
    };
    // After the first tick or from the reloaded UI, only an identical re-arm is accepted.
    if x4::gate::tick() != 0 || !x4::gate::on_frame_thread() {
        return STATE.source.armed.is_set() && STATE.source.mode.get() == mode;
    }
    STATE.source.mode.set(mode);
    STATE.source.armed.set(true);
    STATE.source.ship_misses.set(0);
    true
}

/// The arm functions' common guard: installed in 'players' mode, before the first step, on the frame thread.
fn arm_allowed() -> bool {
    STATE.installed.is_set()
        && STATE.mode.get() == Mode::PLAYERS
        && x4::gate::tick() == 0
        && x4::gate::on_frame_thread()
}

/// gate.view_points_mask(mask): the pilot slots that count (bit k-1 = slot k; measurement only).
pub fn mask_arm(mask: f64) -> bool {
    if !arm_allowed()
        || !mask.is_finite()
        || mask < 0.0
        || mask > MASK_ALL as f64
        || x4::math::floor(mask) != mask
    {
        return false;
    }
    STATE.source.slot_mask.set(x4::float::to_u32_c(mask));
    STATE.source.masked.set(0);
    true
}

/// gate.view_present(mode): a slot nobody is at is no view point (0 off, 1 'left', 2 'all').
pub fn present_arm(mode: f64) -> bool {
    if !arm_allowed() || (mode != 0.0 && mode != 1.0 && mode != 2.0) {
        return false;
    }
    c_api::view_present_set(x4::float::to_i32_c(mode));
    STATE.source.nobody.set(0);
    STATE.source.nobody_mask.set(0);
    true
}

/// The index in the latched list of pilot slot `slot`'s view point (a slot left out moves the later ones up).
pub fn slot_index_find(slot: u32) -> Option<usize> {
    let mut index = 0;
    while STATE.latched.get() != 0 && index < STATE.count.get() as usize && index < POINTS_MAX {
        if u32::from(STATE.slots.at(index)) == slot {
            return Some(index);
        }
        index += 1;
    }
    None
}

// ---- Taking the view points ----

/// A dead slot 2..N seated in its own spacesuit: that suit and its runtime ID (slot 1's suit is X4's player's).
fn dead_suit_find(slot: u32) -> Option<(Component, u64)> {
    if c_api::death_armed() == 0 || !(2..=c_api::PILOT_SLOTS).contains(&slot) {
        return None;
    }
    if c_api::dead_in_suit(slot) == 0 {
        return None;
    }
    let suit = c_api::seat_ship(slot)?;
    let runtime = c_api::seat_runtime(slot);
    if runtime == 0 {
        return None;
    }
    Some((suit, runtime))
}

/// Only a known destination outside the ship's zone needs a new point.
fn different_zone<T: Eq>(destination: Option<T>, ship_zone: impl FnOnce() -> Option<T>) -> bool {
    destination.is_some() && destination != ship_zone()
}

/// A teleported walker needs attention and a physics scene around the new container.
fn follow(slot: u32, ship: Option<Component>) -> Option<(Component, u64)> {
    let class = x4::data::class_id::proposed::CONTAINER as i32;
    let container = class_find(c_api::slot_parent(slot), class)?;
    if Some(container) == ship || !different_zone(zone_find(Some(container)), || zone_find(ship)) {
        return None;
    }
    let id = container.runtime_id().filter(|&id| id != 0)?;
    Some((container, id))
}

/// With pilot slots: each slot's ship, or a dead slot's suit, in slot order, without the slots left out.
fn slots_latch(tick: u64, set: &mut LatchSet) {
    set.source = LatchSource::SLOTS;
    for index in 0..(c_api::pilot_slot_count() as usize).min(POINTS_MAX) {
        let slot = index as u32 + 1;
        let mut wanted = c_api::slot_runtime(index as u32);
        let mut object = c_api::slot_object(index as u32);
        let mut suit = false;
        if c_api::slot_someone(slot, tick) == 0 {
            // native_gate_view_present
            STATE.source.nobody.bump();
            set.nobody |= 1 << index;
            continue;
        }
        if object.is_none() {
            let Some((dead_suit, runtime)) = dead_suit_find(slot) else { continue };
            object = Some(dead_suit);
            wanted = runtime;
            suit = true;
        }
        if (STATE.source.slot_mask.get() >> index) & 1 == 0 {
            STATE.source.masked.bump();
            continue;
        }
        let Some(mut id) = object.and_then(Component::runtime_id).filter(|&id| id == wanted) else {
            STATE.counts.unreadable.bump();
            continue;
        };
        if !suit && let Some((container, runtime)) = follow(slot, object) {
            object = Some(container);
            id = runtime;
            set.followed += 1;
        }
        let at = set.count as usize;
        set.points[at] = object;
        set.ids[at] = id;
        set.slots[at] = slot as u8;
        set.count += 1;
        set.suits += u32::from(suit);
    }
}

/// Without pilot slots: X4's local player object, or the container it occupies.
fn player_latch(set: &mut LatchSet) {
    set.source = LatchSource::PLAYER;
    let mut point = Universe::live().and_then(Universe::player);
    if let Some(player) = point
        && STATE.source.mode.get() == SourceMode::SHIP
    {
        match player.occupied_container() {
            Some(container) => {
                point = Some(container);
                set.source = LatchSource::SHIP;
            }
            None => STATE.source.ship_misses.bump(),
        }
    }
    if point.is_some() && STATE.source.slot_mask.get() & 1 == 0 {
        STATE.source.masked.bump();
        point = None;
    }
    let Some(point) = point else { return };
    if let Some(id) = point.runtime_id() {
        set.points[0] = Some(point);
        set.ids[0] = id;
        set.slots[0] = 1;
        set.count = 1;
    }
}

/// Each point's zone, and the zone it left when it is the same point in another sector than at the last latch
/// (and that zone still lives). True when a point or its zone differs from the last latch.
fn zones_latch(set: &mut LatchSet) -> bool {
    let mut changed = false;
    for index in 0..set.count as usize {
        set.zones[index] = zone_find(set.points[index]);
        if let Some(zone) = set.zones[index] {
            set.zone_ids[index] = zone.runtime_id().unwrap_or(0);
        }
        let old = STATE.before.zones.at(index);
        if STATE.latched.get() != 0
            && index < STATE.count.get() as usize
            && set.points[index] == STATE.points.at(index)
            && set.ids[index] == STATE.ids.at(index)
            && set.zones[index].is_some()
            && old.is_some()
            && set.zones[index] != old
        {
            let was = old.and_then(Component::runtime_id);
            if was.is_some_and(|was| was != 0 && was == STATE.before.zone_ids.at(index))
                && sector_find(old) != sector_find(set.zones[index])
            {
                set.left[index] = old;
            }
        }
        if set.points[index] != STATE.points.at(index) || set.zones[index] != STATE.before.zones.at(index) {
            changed = true;
        }
    }
    changed
}

/// The new set becomes the latched set; the old one is kept as the set before when it changed.
fn points_store(set: &LatchSet, changed: bool) {
    if changed {
        for index in 0..STATE.count.get() as usize {
            STATE.before.points.set_at(index, STATE.points.at(index));
            STATE.before.ids.set_at(index, STATE.ids.at(index));
        }
        STATE.before.count.set(STATE.count.get());
    }
    STATE.points.store(set.points);
    STATE.ids.store(set.ids);
    STATE.count.set(set.count);
    STATE.before.source.set(set.source);
    STATE.before.suits.set(set.suits);
    STATE.before.followed.set(set.followed);
    if set.followed != 0 {
        STATE.before.follow_latches.bump();
    }
    STATE.slots.store(set.slots);
    STATE.source.nobody_mask.set(set.nobody);
    STATE.before.zones.store(set.zones);
    STATE.before.zone_ids.store(set.zone_ids);
    STATE.latched.set(1);
    STATE.counts.latches.bump();
}

/// Recomputes the chains a changed set touches: zones points left for another sector, the live player at the first
/// latch when slots are masked, the former points that still live, the new points (in that order).
fn chains_refresh(tick: u64, set: &LatchSet, first: bool, owed: u32) {
    if let Some(before_refresh) = STATE.before_refresh.get() {
        before_refresh(tick);
        for left in set.left[..set.count as usize].iter().filter(|left| left.is_some()) {
            STATE.refresh.sector_moves.bump();
            chain_refresh(*left);
        }
    }
    if (first || owed & 2 != 0) && STATE.source.slot_mask.get() != MASK_ALL {
        let live = Universe::live().and_then(Universe::player);
        if live.is_some() {
            chain_refresh(live);
        }
    }
    for index in 0..STATE.before.count.get() as usize {
        let former = STATE.before.points.at(index);
        if former.and_then(Component::runtime_id) == Some(STATE.before.ids.at(index)) {
            chain_refresh(former);
        }
    }
    for &point in &set.points[..set.count as usize] {
        chain_refresh(point);
    }
}

/// Latches this tick's view points. Without `refresh` (a joiner's latch at its admission) no level is recomputed:
/// the session did that long before, and the latch at the next tick finds the same view points as the session's.
pub fn viewpoints_latch(tick: u64, refresh: bool) -> bool {
    let mut set = LatchSet::EMPTY;
    let first = STATE.latched.get() == 0;
    if c_api::pilot_slot_count() != 0 {
        slots_latch(tick, &mut set);
    } else {
        player_latch(&mut set);
    }
    let mut changed = STATE.latched.get() == 0 || set.count != STATE.count.get();
    if zones_latch(&mut set) {
        changed = true;
    }
    points_store(&set, changed);
    let owed = STATE.refresh.owed.get();
    let refreshing = refresh && (changed || owed != 0) && STATE.mode.get() == Mode::PLAYERS;
    if refreshing && STATE.refresh_hold.get().is_some_and(|hold| hold() != 0) {
        STATE.refresh.owed.set(1 | if first { 2 } else { owed & 2 });
        STATE.refresh_holds.bump();
    } else if refreshing {
        STATE.refresh.owed.set(0);
        chains_refresh(tick, &set, first, owed);
    }
    if STATE.phantoms.players.get() != 0 {
        phantoms_arm::phantoms_latch(tick, refresh);
    }
    // Cutscene camera shots noted or ended since the last latch.
    c_api::cutscene_cameras_latch();
    true
}

/// gate.view_points_frame(tick): step slot 6 of every admitted step, on the frame thread, under the lock. A failed
/// guard counts as a failure: the next gate check stops the gate.
pub fn frame_latch(tick: u64) -> bool {
    if !STATE.installed.is_set()
        || !STATE.lock_ready.is_set()
        || !x4::gate::active()
        || !x4::gate::on_frame_thread()
        || tick != x4::gate::tick()
    {
        STATE.arming.stage.set(CText::of(c"frame_guard"));
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    STATE.lock.with(|| viewpoints_latch(tick, true))
}

#[cfg(test)]
mod tests {
    use super::different_zone;

    /// Short-circuit an unknown destination and keep the ship in a shared zone.
    #[test]
    fn only_follow_across_zones() {
        assert!(!different_zone(None::<u32>, || panic!("unexpected ship read")));
        assert!(!different_zone(Some(3), || Some(3)));
        assert!(different_zone(Some(3), || Some(4)));
        assert!(different_zone(Some(3), || None));
    }
}
