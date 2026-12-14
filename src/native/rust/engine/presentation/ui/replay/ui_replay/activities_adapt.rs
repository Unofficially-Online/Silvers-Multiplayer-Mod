//! The adapter for slots 2..N: an activity start or stop inside slot k's scope runs md/modes.xml's rules for slot
//! k's player and X4's setter; the setter's event to slot k's listeners; the menu hold's travel test (C's
//! ui_replay/travel.h).
use x4::data::{changed_player_activity_event, component, player, thread_state, travel_drive};
use x4::guard;
use x4::{Address, Ordering, image, os, tls};

use super::c_api;
use super::state::STATE;
use super::types::{
    ACTIVITY_EVENT_BEFORE, ACTIVITY_EVENT_NOW, ACTIVITY_EVENT_SIZE, ACTIVITY_EVENTS, ACTIVITY_SCAN_LONG,
    ACTIVITY_SCAN_MODE, ACTIVITY_SETA, ACTIVITY_TRAVEL, PILOT_SLOTS,
};

/// X4's ChangedPlayerActivityEvent as the setter sends it (16-aligned, as C's buffer).
#[repr(C, align(16))]
struct ActivityEvent {
    /// The event's bytes.
    bytes: [u8; ACTIVITY_EVENT_SIZE],
}

/// Whether the ship's travel drive is charging or running (C's uirep_drive_active).
fn drive_active(ship: Address) -> bool {
    let drive = c_api::x4_drive_of(ship);
    !drive.is_null()
        && drive.offset(travel_drive::proposed::STATE).read::<u8>().is_some_and(|active| active != 0)
}

/// Slot k's activity as X4 keeps it (a plain load of its player, as C's memcpy).
fn activity_of(player_k: Address) -> i32 {
    player_k.offset(player::ACTIVITY).load_plain::<i32>()
}

/// The menu hold of players/input/pilot_stock: slot k sits at its controls with the travel activity or its ship's
/// travel drive running (C's uirep_menu_hold_travel; read inside slot k's scope).
pub fn menu_hold_travel(k: u32) -> i32 {
    if let Some(test) = STATE.travel.menu_hold_test.get() {
        return c_api::call_menu_hold_test(test, k);
    }
    if k < 2 || k as usize > PILOT_SLOTS {
        return 0;
    }
    let (ship, player_k) = (c_api::slot_ship(k), c_api::slot_player(k));
    if !c_api::slot_seated(k)
        || c_api::slot_walking(k)
        || ship.is_null()
        || player_k.is_null()
        || c_api::slot_dead(k)
    {
        return 0;
    }
    let Some(activity) = player_k.offset(player::ACTIVITY).read::<i32>() else {
        return 0;
    };
    i32::from(activity == ACTIVITY_TRAVEL || (c_api::x4_drive_known() && drive_active(ship)))
}

/// The setter's ChangedPlayerActivityEvent to slot k's own listeners also goes to the scripts nobody owns, as slot
/// k's (players/slots/pilot_death's forward; C's uirep_activity_tell).
fn activity_tell(k: u32, before: i32, activity: i32) {
    if k < 2
        || k as usize > PILOT_SLOTS
        || activity == before
        || !(0..ACTIVITY_EVENTS).contains(&activity)
        || c_api::scope_slot() != k
        || os::thread_id() != c_api::ui_thread()
    {
        return;
    }
    if activity_of(c_api::slot_player(k)) != activity {
        return; // the setter refused it: no event
    }
    let mut event = ActivityEvent { bytes: [0; ACTIVITY_EVENT_SIZE] };
    let vtable = image::address_in(c_api::pnat_base(), changed_player_activity_event::global::VTABLE.rva);
    event.bytes[..8].copy_from_slice(&(vtable.value() as u64).to_ne_bytes());
    event.bytes[ACTIVITY_EVENT_NOW..ACTIVITY_EVENT_NOW + 4].copy_from_slice(&activity.to_ne_bytes());
    event.bytes[ACTIVITY_EVENT_BEFORE..ACTIVITY_EVENT_BEFORE + 4].copy_from_slice(&before.to_ne_bytes());
    // the game time of this thread's X4 block (TLS slot 0), read guarded
    let block = tls::x4_block();
    let now = if block.is_null() {
        0.0
    } else {
        block.offset(thread_state::GAME_TIME).read::<f64>().unwrap_or(0.0)
    };
    STATE.travel.activity_told.fetch_add(1, Ordering::SeqCst);
    match STATE.travel.activity_tell_test.get() {
        Some(test) => c_api::call_activity_tell_test(test, k, &event.bytes),
        None => c_api::forward_event(k, &mut event.bytes, now),
    }
}

/// X4's setter for slot k's player; what it causes comes back through the adapter and is the setter's (C's
/// uirep_set_activity).
pub fn set_activity(k: u32, activity: i32) {
    let player_k = c_api::slot_player(k);
    let before = activity_of(player_k);
    let depth = &STATE.travel.setter_depth;
    depth.set(depth.get() + 1);
    guard::finally(|| c_api::x4_set_activity(player_k, activity), || depth.set(depth.get() - 1));
    activity_tell(k, before, activity);
}

/// md/modes.xml's start for slot k's player: its check, then the setter (C's uirep_adapter_start). A travel start
/// while slots' travel start runs waits for its end (players/slots/pilot_travel hands it back).
pub fn adapter_start(k: u32, activity: i32) {
    if STATE.travel.setter_depth.get() != 0 {
        STATE.scope_nested.fetch_add(1, Ordering::SeqCst);
        return;
    }
    if activity == ACTIVITY_TRAVEL && STATE.travel.defer.get() != 0 {
        c_api::set_travel_held(k);
        STATE.travel.deferred.fetch_add(1, Ordering::SeqCst);
        return;
    }
    let player_k = c_api::slot_player(k);
    let current = activity_of(player_k);
    if activity == current {
        return;
    }
    if activity == ACTIVITY_SCAN_LONG && c_api::scan_long_armed() {
        // the long-range scan: X4's own "can scan" test, then the activity
        if !c_api::scan_long_may_start(player_k) {
            STATE.unavailable.fetch_add(1, Ordering::SeqCst);
            return;
        }
        start_after(k, current, activity);
        return;
    }
    if activity == ACTIVITY_SCAN_MODE && c_api::scan_mode_armed() {
        // the scan mode: its one check is a ship the player sits in, or a suit
        if c_api::slot_ship(k).is_null() || c_api::slot_runtime(k) == 0 || c_api::slot_walking(k) {
            STATE.unavailable.fetch_add(1, Ordering::SeqCst);
            c_api::scan_mode_unavailable_bump();
            return;
        }
        if current != 0 {
            set_activity(k, 0);
        }
        set_activity(k, activity);
        c_api::set_scan_mode_ship(k, c_api::slot_runtime(k));
        STATE.scope_start.fetch_add(1, Ordering::SeqCst);
        c_api::scan_mode_starts_bump();
        return;
    }
    if activity == ACTIVITY_SETA && c_api::seta_armed() {
        // SETA: in control position, SETA available
        if !c_api::seta_may_start(player_k) {
            STATE.unavailable.fetch_add(1, Ordering::SeqCst);
            return;
        }
        start_after(k, current, activity);
        return;
    }
    if activity != ACTIVITY_TRAVEL {
        STATE.scope_refused.fetch_add(1, Ordering::SeqCst);
        return;
    }
    travel_start(k, current, activity);
}

/// The current activity off, the new one on, counted (the long-range scan's and SETA's start).
fn start_after(k: u32, current: i32, activity: i32) {
    if current != 0 {
        set_activity(k, 0);
    }
    set_activity(k, activity);
    STATE.scope_start.fetch_add(1, Ordering::SeqCst);
}

/// md/modes.xml's travel for slot k: the ship can travel or its drive runs; the last ship noted, the setter.
fn travel_start(k: u32, current: i32, activity: i32) {
    let ship = c_api::slot_ship(k);
    let driving = drive_active(ship);
    if !c_api::x4_can_travel(ship) && !driving {
        STATE.unavailable.fetch_add(1, Ordering::SeqCst);
        return;
    }
    if let Some(id) = ship.offset(component::RUNTIME_ID.offset).read::<u64>() {
        c_api::slot_player(k).offset(player::LAST_CONTROLLED_SHIP_ID).store_plain(id);
    }
    set_activity(k, activity);
    // A drive running with no activity and no autopilot is a stopped autopilot's leftover: the player's key ends
    // it (travel_left=). X4 leaves it to the autopilot script, which slot k's ship may never run.
    let autopilot =
        || image::address_in(c_api::pnat_base(), player::global::AUTOPILOT_SHIP_ID.rva).read::<u64>();
    if driving && current == 0 && autopilot() == Some(0) {
        set_activity(k, 0);
        STATE.travel_left.fetch_add(1, Ordering::SeqCst);
        return;
    }
    STATE.scope_start.fetch_add(1, Ordering::SeqCst);
}

/// md/modes.xml's stop for slot k's player (C's uirep_adapter_stop).
pub fn adapter_stop(k: u32, activity: i32) {
    if STATE.travel.setter_depth.get() != 0 {
        STATE.scope_nested.fetch_add(1, Ordering::SeqCst);
        return;
    }
    let current = activity_of(c_api::slot_player(k));
    if current == 0 || activity != current {
        return;
    }
    set_activity(k, 0);
    if activity == ACTIVITY_SCAN_MODE && c_api::scan_mode_armed() {
        c_api::set_scan_mode_ship(k, 0);
        c_api::scan_mode_stops_bump();
    }
    STATE.scope_stop.fetch_add(1, Ordering::SeqCst);
}
