//! The launcher's Move (U::BombLauncher slot 674 while armed): X4's Move in the launcher's slot scope with the
//! slot's trigger bytes of the tick and its recorded camera pick in place, then both put back.
use x4::facts::Global;
use x4::{Address, Ordering, data, image, os};

use super::c_api;
use super::launcher_find::{component, note_class, singleton, slot_of};
use super::state::STATE;
use super::types::{NO_PICK_DISTANCE, PICK_BYTES};

/// The four trigger globals: the primary trigger's keys and axes, the secondary's keys and axes.
const TRIGGERS: [Global; 4] = [
    data::player_input::global::TRIGGER_PRIMARY_KEYS,
    data::player_input::global::TRIGGER_PRIMARY_AXES,
    data::player_input::global::TRIGGER_SECONDARY_KEYS,
    data::player_input::global::TRIGGER_SECONDARY_AXES,
];

/// The four trigger bytes, each a volatile load in C's order (pbomb_bytes).
pub fn trigger_bytes() -> [u8; 4] {
    let mut out = [0u8; 4];
    for (byte, global) in out.iter_mut().zip(TRIGGERS) {
        *byte = image::load_value::<u8>(&global);
    }
    out
}

/// Sets the four trigger bytes, each a volatile store in C's order (pbomb_set_bytes).
pub fn set_trigger_bytes(bytes: [u8; 4]) {
    for (byte, global) in bytes.into_iter().zip(TRIGGERS) {
        image::store_value(&global, byte);
    }
}

/// X4's Move with the four bytes 0 (a slot that cannot act now): no shot, no detonation (pbomb_neutral).
fn neutral(launcher: Address, a2: Address, a3: Address, a4: Address) {
    let saved = trigger_bytes();
    set_trigger_bytes([0; 4]);
    c_api::call_original(launcher, a2, a3, a4);
    set_trigger_bytes(saved);
}

/// The slot's pick of this tick into the player's pick block; none: distance -1, no component (pbomb_write_pick).
fn write_pick(player: Address, k: u32, tick: u64) {
    let block_at = player.offset(data::player::PICK_POINT);
    let mut block = block_at.load_plain::<[u8; PICK_BYTES]>();
    let state = c_api::stock_pick(k - 1);
    let mut found = Address::NULL;
    if state.tick == tick && state.pick != 0 {
        found = component(state.pick);
        if found.is_null() {
            STATE.counts.pick_lost.fetch_add(1, Ordering::SeqCst);
        }
    }
    let distance_at = data::player_pick::proposed::DISTANCE_20;
    if !found.is_null() {
        put_floats(&mut block, 0, &state.point);
        put_floats(&mut block, data::player_pick::proposed::VECTOR, &state.vector);
        block[distance_at..distance_at + 4].copy_from_slice(&state.distance.to_ne_bytes());
        STATE.counts.picks[k as usize].fetch_add(1, Ordering::SeqCst);
    } else {
        block[..distance_at].fill(0);
        block[distance_at..distance_at + 4].copy_from_slice(&NO_PICK_DISTANCE.to_ne_bytes());
    }
    let component_at = data::player_pick::proposed::COMPONENT_28;
    block[component_at..component_at + 8].copy_from_slice(&(found.value() as u64).to_ne_bytes());
    block_at.store_plain(block);
}

/// Four floats into a byte block at `offset` (C's memcpy of 16 bytes).
fn put_floats(block: &mut [u8; PICK_BYTES], offset: usize, floats: &[f32; 4]) {
    for (i, value) in floats.iter().enumerate() {
        block[offset + 4 * i..offset + 4 * i + 4].copy_from_slice(&value.to_ne_bytes());
    }
}

/// Opens the slot's scope for the Move when it is another slot's; Some(scoped) to go on, None refused (the
/// scope part of pbomb_move).
fn open_scope(k: u32) -> Option<bool> {
    let scope = c_api::scope_slot();
    if k >= 2 && scope != k {
        if c_api::scope_slot() != 0 {
            return None;
        }
        let entered = match STATE.tests.enter.get() {
            Some(test) => c_api::call_scope_test(test, k) != 0,
            None => c_api::slot_enter(k) != 0,
        };
        return if entered { Some(true) } else { None };
    }
    if k == 1 && scope != 0 {
        return None;
    }
    Some(false)
}

/// The Move with the slot's bytes and pick in place, then put back (the player's part of pbomb_move).
fn move_as_slot(launcher: Address, a2: Address, a3: Address, a4: Address, player: Address, k: u32) {
    let tick = c_api::issued();
    let i = k - 1;
    let fire = c_api::fire_tick(i) == tick && c_api::fire_on(i) != 0;
    let fire2 = c_api::fire_tick(i) == tick && c_api::fire2_on(i) != 0 && c_api::scan_long_on(k) == 0;
    let now = [u8::from(fire), 0, u8::from(fire2), 0];
    let block_at = player.offset(data::player::PICK_POINT);
    let block = block_at.load_plain::<[u8; PICK_BYTES]>();
    let saved = trigger_bytes();
    write_pick(player, k, tick);
    set_trigger_bytes(now);
    c_api::call_original(launcher, a2, a3, a4);
    set_trigger_bytes(saved);
    block_at.store_plain(block);
    if fire {
        STATE.counts.shots[k as usize].fetch_add(1, Ordering::SeqCst);
    }
    if fire2 {
        STATE.counts.detonations[k as usize].fetch_add(1, Ordering::SeqCst);
    }
    STATE.last_tick.set(tick);
    STATE.last_slot.set(k);
}

/// U::BombLauncher slot 674 while armed (pbomb_move): X4's Move as it is off the frame thread and for a launcher of
/// no slot; with the bytes 0 outside the live window or where the scope cannot open; else as the slot's player.
pub fn launcher_move(launcher: Address, a2: Address, a3: Address, a4: Address) {
    let c = &STATE.counts;
    c.moves.fetch_add(1, Ordering::SeqCst);
    if STATE.tests.thread_any.get() == 0 && os::thread_id() != c_api::ui_thread() {
        c.elsewhere.fetch_add(1, Ordering::SeqCst);
        c_api::call_original(launcher, a2, a3, a4);
        return;
    }
    let k = slot_of(launcher);
    if k == 0 {
        c.other.fetch_add(1, Ordering::SeqCst);
        c_api::call_original(launcher, a2, a3, a4);
        return;
    }
    if STATE.tests.live_any.get() == 0 && !c_api::live_window() {
        c.idle.fetch_add(1, Ordering::SeqCst);
        neutral(launcher, a2, a3, a4);
        return;
    }
    c.slots[k as usize].fetch_add(1, Ordering::SeqCst);
    note_class(launcher);
    let Some(scoped) = open_scope(k) else {
        c.refused.fetch_add(1, Ordering::SeqCst);
        neutral(launcher, a2, a3, a4);
        return;
    };
    let player = singleton();
    if player.is_null() || player != c_api::replay_slot_player(k) {
        c.refused.fetch_add(1, Ordering::SeqCst);
        neutral(launcher, a2, a3, a4);
    } else {
        move_as_slot(launcher, a2, a3, a4, player, k);
    }
    if scoped {
        let left = match STATE.tests.leave.get() {
            Some(test) => c_api::call_scope_test(test, k) != 0,
            None => c_api::slot_leave(k) != 0,
        };
        if !left {
            c.leave_fails.fetch_add(1, Ordering::SeqCst);
            c_api::note_scope_leave();
        }
    }
}
