//! The latch: each admitted frame (slot 6, gate.view_points_frame) takes the view points for the next frames, and a
//! changed set or view point zone recomputes the chains of the old and new view points.
use core::ffi::{c_int, c_void};
use core::ptr::null_mut;
use core::sync::atomic::Ordering;

use x4::data::{component, entity};
use x4::{Component, bridge, mem, os};

use crate::evaluate::{class_of, live_player, refresh_chain, zone_of};
use crate::neighbours::*;
use crate::phantoms;
use crate::state::*;

/// Slots: 0 none, 1 pilot slots, 2 the player object, 3 the ship it occupies.
pub const SOURCE_SLOTS: u32 = 1;
pub const SOURCE_PLAYER: u32 = 2;
pub const SOURCE_SHIP: u32 = 3;
/// The occupied list is scanned this far.
const OCCUPIED_SCAN: usize = 64;
const CHAIN_DEPTH: usize = 17;
/// view_refresh_owed: bit 0 a refresh owed, bit 1 the first latch's own part with it.
const OWED: u32 = 1;
const OWED_FIRST: u32 = 2;

/// The container the player occupies (as U::GetPlayerOccupiedShip, read-only): the first non-null entry of the
/// occupied list that is also an ancestor of the player; null when none.
pub fn occupied(player: *mut u8) -> *mut u8 {
    if player.is_null() {
        return null_mut();
    }
    let (Some(begin), Some(end)) = (
        mem::read_at::<*mut u8>(player, entity::OCCUPIED_BEGIN.offset),
        mem::read_at::<*mut u8>(player, entity::OCCUPIED_END.offset),
    ) else {
        return null_mut();
    };
    if begin.is_null() || end < begin {
        return null_mut();
    }
    let mut entry: *mut u8 = null_mut();
    let mut i = 0usize;
    while entry.is_null() && i < OCCUPIED_SCAN && begin.wrapping_add(i * 8) < end {
        match mem::read::<*mut u8>(begin.wrapping_add(i * 8)) {
            Some(e) => entry = e,
            None => return null_mut(),
        }
        i += 1;
    }
    if entry.is_null() {
        return null_mut();
    }
    let Some(mut a) = mem::read_at::<*mut u8>(player, component::PARENT.offset) else { return null_mut() };
    let mut depth = 0;
    while !a.is_null() && depth < CHAIN_DEPTH {
        if a == entry {
            return entry;
        }
        match mem::read_at::<*mut u8>(a, component::PARENT.offset) {
            Some(next) => a = next,
            None => return null_mut(),
        }
        depth += 1;
    }
    null_mut()
}

/// Before the first admitted frame, on the MoveWorker: 'player' or 'ship'.
pub fn source_arm(name: Option<&[u8]>) -> bool {
    let mode = match name {
        Some(b"player") => VIEW_SOURCE_PLAYER,
        Some(b"ship") => VIEW_SOURCE_SHIP,
        _ => return false,
    };
    // After the first tick or from the reloaded UI, only an identical re-arm is accepted.
    if bridge::tick() != 0 || os::thread_id() != bridge::ui_thread() {
        return view_source_armed.get() != 0 && view_source_mode.get() == mode;
    }
    view_source_mode.set(mode);
    view_source_armed.set(1);
    view_ship_misses.set(0);
    true
}

fn before_first_frame_players() -> bool {
    view_installed.get() != 0
        && view_mode.get() == VIEW_PLAYERS
        && bridge::tick() == 0
        && os::thread_id() == bridge::ui_thread()
}

pub fn present_arm(mode: f64) -> bool {
    if !before_first_frame_players() || (mode != 0.0 && mode != 1.0 && mode != 2.0) {
        return false;
    }
    x4vp_c_view_present_set(mode as c_int);
    view_nobody.set(0);
    view_nobody_mask.set(0);
    true
}

/// The latched view point of pilot slot `slot` as an index of the list, -1 none.
pub fn index_of_slot(slot: u32) -> c_int {
    let mut i = 0usize;
    while view_latched.get() != 0 && i < view_count.get() as usize && i < VIEW_MAX {
        if u32::from(view_slots.at(i)) == slot {
            return i as c_int;
        }
        i += 1;
    }
    -1
}

pub fn mask_arm(mask: f64) -> bool {
    if !before_first_frame_players()
        || !mask.is_finite()
        || mask < 0.0
        || mask > f64::from(VIEW_MASK_ALL)
        || x4::float::floor(mask) != mask
    {
        return false;
    }
    view_slot_mask.set(mask as u32);
    view_masked.set(0);
    true
}

/// Slot 6 of every admitted frame: latch the view points for the next frames.
pub fn frame(tick: u64) -> bool {
    if view_installed.get() == 0
        || view_lock_ready.get() == 0
        || bridge::active() == 0
        || os::thread_id() != bridge::ui_thread()
        || tick != bridge::tick()
    {
        view_stage.set(c"frame_guard".as_ptr());
        view_failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    view_lock.with(|| frame_locked(tick))
}

pub fn frame_locked(tick: u64) -> bool {
    frame_latch(tick, true)
}

/// `refresh` false (a joiner's latch at its admission, the MoveWorker parked): the latch without the attention
/// refresh a change brings, which the session made long before.
pub fn frame_latch(tick: u64, refresh: bool) -> bool {
    let mut points = [null_mut::<c_void>(); VIEW_MAX];
    let mut ids = [0u64; VIEW_MAX];
    let mut slots = [0u8; VIEW_MAX];
    let (mut n, source, mut suits, mut nobody);
    (n, suits, nobody) = (0usize, 0u32, 0u32);
    let first = view_latched.get() == 0;
    // Hybrid sectors: the split starts at this latch; another client's owned slot is no view point here.
    let hybrid_start = x4vp_c_hyb_latch_begin(tick) != 0;
    let mut own_index: c_int = -1;
    let slot_count = x4vp_c_slot_count();
    let mut source_now = SOURCE_SLOTS;
    if slot_count != 0 {
        let mut i = 0u32;
        while i < slot_count && (i as usize) < VIEW_MAX {
            let (mut object, mut want) = (null_mut::<u8>(), 0u64);
            x4vp_c_slot(i, &mut object, &mut want);
            let mut suit = false;
            if x4vp_c_slot_someone(i + 1, tick) == 0 {
                view_nobody.bump();
                nobody |= 1 << i;
                i += 1;
                continue;
            }
            if object.is_null() {
                object = x4vp_c_dead_suit(i + 1, &mut want).map_or(null_mut(), Component::ptr);
                if object.is_null() {
                    i += 1;
                    continue;
                }
                suit = true;
            }
            if (view_slot_mask.get() >> i) & 1 == 0 {
                view_masked.bump();
                i += 1;
                continue;
            }
            if x4vp_c_hyb_latch_skip(i) != 0 {
                i += 1;
                continue;
            }
            match mem::read_at::<u64>(object, component::RUNTIME_ID.offset) {
                Some(id) if id == want => {
                    if x4vp_c_hyb_latch_own(i) != 0 {
                        own_index = n as c_int;
                    }
                    points[n] = object.cast();
                    ids[n] = id;
                    slots[n] = (i + 1) as u8;
                    n += 1;
                    suits += u32::from(suit);
                }
                _ => view_unreadable.bump(),
            }
            i += 1;
        }
    } else {
        let mut p = live_player();
        source_now = SOURCE_PLAYER;
        if !p.is_null() && view_source_mode.get() == VIEW_SOURCE_SHIP {
            let ship = occupied(p.cast());
            if !ship.is_null() {
                p = ship.cast();
                source_now = SOURCE_SHIP;
            } else {
                view_ship_misses.bump();
            }
        }
        if !p.is_null() && view_slot_mask.get() & 1 == 0 {
            view_masked.bump();
            p = null_mut();
        }
        if !p.is_null() {
            if let Some(id) = mem::read_at::<u64>(p.cast(), component::RUNTIME_ID.offset) {
                points[0] = p;
                ids[0] = id;
                slots[0] = 1;
                n = 1;
            }
        }
    }
    source = source_now;
    let mut changed = view_latched.get() == 0 || n != view_count.get() as usize || hybrid_start;
    let mut zones = [null_mut::<c_void>(); VIEW_MAX];
    let mut left = [null_mut::<c_void>(); VIEW_MAX];
    let mut zone_ids = [0u64; VIEW_MAX];
    for i in 0..n {
        zones[i] = zone_of(points[i]);
        if !zones[i].is_null() {
            mem::read_into(
                zones[i].cast::<u8>().wrapping_add(component::RUNTIME_ID.offset),
                &mut zone_ids[i],
            );
        }
        // The same view point in another sector than at the last latch: the zone it left, when that still lives.
        let old = view_previous_zone.at(i);
        if view_latched.get() != 0
            && i < view_count.get() as usize
            && points[i] == view_points.at(i)
            && ids[i] == view_ids.at(i)
            && !zones[i].is_null()
            && !old.is_null()
            && zones[i] != old
        {
            let was = mem::read_at::<u64>(old.cast(), component::RUNTIME_ID.offset);
            if let Some(was) = was {
                if was != 0
                    && was == view_previous_zone_id.at(i)
                    && class_of(old, x4::data::sector::CLASS_ID)
                        != class_of(zones[i], x4::data::sector::CLASS_ID)
                {
                    left[i] = old;
                }
            }
        }
        if !changed && (points[i] != view_points.at(i) || zones[i] != view_previous_zone.at(i)) {
            changed = true;
        }
    }
    if changed {
        for i in 0..view_count.get() as usize {
            view_previous.set_at(i, view_points.at(i));
            view_previous_ids.set_at(i, view_ids.at(i));
        }
        view_previous_count.set(view_count.get());
    }
    view_points.store(points);
    view_ids.store(ids);
    view_count.set(n as u32);
    view_source.set(source);
    view_suits.set(suits);
    view_slots.store(slots);
    view_nobody_mask.set(nobody);
    view_previous_zone.store(zones);
    view_previous_zone_id.store(zone_ids);
    view_latched.set(1);
    view_latches.bump();
    x4vp_c_hyb_view_index_set(own_index); // before the refreshes: they evaluate with the split
    let owed = view_refresh_owed.get();
    let players = view_mode.get() == VIEW_PLAYERS;
    if refresh && (changed || owed != 0) && players && view_refresh_hold.get().is_some_and(|hold| hold() != 0)
    {
        view_refresh_owed.set(OWED | if first { OWED_FIRST } else { owed & OWED_FIRST });
        view_refresh_holds.bump();
    } else if refresh && (changed || owed != 0) && players {
        view_refresh_owed.set(0);
        if let Some(before) = view_before_refresh.get() {
            // the scenes' table first, then the sectors the view points left
            before(tick);
            for &l in &left[..n] {
                if !l.is_null() {
                    view_sector_moves.bump();
                    refresh_chain(l);
                }
            }
        }
        if (first || owed & OWED_FIRST != 0) && view_slot_mask.get() != VIEW_MASK_ALL {
            // the live player object answered before this latch
            let p = live_player();
            if !p.is_null() {
                refresh_chain(p);
            }
        }
        for i in 0..view_previous_count.get() as usize {
            // only a still-live former view point
            let previous = view_previous.at(i);
            if mem::read_at::<u64>(previous.cast(), component::RUNTIME_ID.offset)
                == Some(view_previous_ids.at(i))
            {
                refresh_chain(previous);
            }
        }
        for &point in &points[..n] {
            refresh_chain(point);
        }
    }
    if view_extra_players.get() != 0 {
        // the phantom players: the chains of the ships they left and the ships they are on now
        let mut former = [null_mut::<c_void>(); VIEW_EXTRA_MAX];
        let mut former_ids = [0u64; VIEW_EXTRA_MAX];
        let mut former_n = 0u32;
        if phantoms::latch(tick, &mut former, &mut former_ids, &mut former_n) && refresh && players {
            for i in 0..former_n as usize {
                if mem::read_at::<u64>(former[i].cast(), component::RUNTIME_ID.offset) == Some(former_ids[i])
                {
                    refresh_chain(former[i]);
                }
            }
            for i in 0..view_extra_count.get() as usize {
                refresh_chain(view_extra_points.at(i));
            }
        }
    }
    x4vp_c_vcam_latch(); // cutscene camera shots noted or ended since the last latch
    x4vp_c_hyb_latch_check(); // the hybrid boundary: owners inside their sectors, nobody else in them
    true
}
