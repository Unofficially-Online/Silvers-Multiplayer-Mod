//! The receipt of the tick's frame for the probe (each slot's activity, soft target, autopilot, weapon groups,
//! flight assist and drones), the soft target sweep of components that left the world and slot 1's soft target
//! trace (C's ui_replay/frame.h).
use x4::data::{component, defensible, player};
use x4::{Address, Ordering, Row, image};

use super::c_api;
use super::state::STATE;
use super::types::{PILOT_SLOTS, TARGET_TRACES, TargetTrace, family};
use super::{natives_apply, targets_stub};

/// A component's in-the-world byte, 0 when it cannot be read.
fn alive_of(object: Address) -> u8 {
    object.offset(component::IN_UNIVERSE.offset).read::<u8>().unwrap_or(0)
}

// When X4 deletes a destroyed component differs by client, and the deletion tells the player's scripts: so the
// target is cleared with X4's own clear as soon as the component is out of the world, the same tick everywhere.
/// A soft target that left the world, at the slot's replay of the tick (slot 1 canonical, slot k inside its
/// scope; C's uirep_target_sweep).
pub fn target_sweep(player_at: Address) {
    if !c_api::armed()
        || c_api::families() & family::TARGET == 0
        || !c_api::x4_target_clear_known()
        || player_at.is_null()
    {
        return;
    }
    let Some(target) = player_at.offset(player::proposed::SOFT_TARGET).read::<u64>().filter(|&id| id != 0)
    else {
        return;
    };
    let object = natives_apply::component(target);
    if object.is_null() {
        return;
    }
    if object.offset(component::IN_UNIVERSE.offset).read::<u8>().is_none_or(|alive| alive != 0) {
        return;
    }
    // the stock function also writes the cycling hint: this client's UI's
    let hint = targets_stub::get_hint();
    c_api::x4_target_clear(object.offset(component::UI_ASSOCIATION));
    targets_stub::set_hint(hint);
    STATE.receipt.target_swept.fetch_add(1, Ordering::SeqCst);
}

/// Slot 1's soft target as each tick's receipt met it, when it changed: the raw field, whether the ID resolved,
/// the component's in-the-world byte (diagnosis, gate.scan_trace; C's uirep_target_trace_note).
fn target_trace_note(tick: u64, raw: u64) {
    let object = if raw != 0 { natives_apply::component(raw) } else { Address::NULL };
    let alive = if object.is_null() { 0 } else { alive_of(object) };
    let row = TargetTrace { tick, raw, found: u8::from(!object.is_null()), alive };
    let traced = STATE.receipt.target_traced.get();
    if traced != 0 {
        let last = STATE.receipt.target_trace.at((traced - 1) as usize % TARGET_TRACES);
        if (last.raw, last.found, last.alive) == (raw, row.found, alive) {
            return;
        }
    }
    STATE.receipt.target_trace.set_at(traced as usize % TARGET_TRACES, row);
    STATE.receipt.target_traced.set(traced.wrapping_add(1));
}

/// Slot 1's soft target trace, oldest first, "tick:raw/found/alive,..." (C's uirep_target_trace_text): the
/// length, 0 when empty or cut.
pub fn target_trace_text(out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let traced = STATE.receipt.target_traced.get();
    let first = traced.saturating_sub(TARGET_TRACES as u32);
    let mut row = Row::begin(out);
    for i in first..traced {
        if row.len() >= capacity {
            break;
        }
        let trace = STATE.receipt.target_trace.at(i as usize % TARGET_TRACES);
        row.append_text(if i > first { "," } else { "" }).append_u64(trace.tick).append_text(":");
        row.append_hex_u64(trace.raw).append_text("/").append_int(i32::from(trace.found));
        row.append_text("/").append_int(i32::from(trace.alive));
    }
    let n = row.len();
    if n > 0 && n < capacity { n as i32 } else { 0 }
}

/// Slot k's autopilot target: slot 1 live, slot k in its store (the bank's per-slot value).
fn autopilot_of(k: u32) -> u64 {
    let rva = player::global::AUTOPILOT_SHIP_ID.rva;
    if k == 1 {
        image::address_in(c_api::pnat_base(), rva).read::<u64>().unwrap_or(0)
    } else {
        c_api::store_read_u64(k, rva).unwrap_or(0)
    }
}

// "PUIREP_1:tick:events:frame hash:results hash", per slot "|activity/target" (",..." for the next), the autopilot
// and weapon groups and the flight family's assist and drones when armed. A soft target out of the world counts
// as none (X4 clears the field when someone asks; a destroyed component leaves the ID table at a moment that
// differs by client).
/// The receipt of the tick's frame for the probe (C's uirep_frame_text): the length, 0 when cut.
pub fn frame_text(out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let tick = STATE.frame_tick.get();
    let results = if STATE.results_tick.get() == tick { STATE.results_hash.get() } else { 0 };
    let mut row = Row::begin(out);
    row.append_text("PUIREP_1:").append_u64(tick).append_text(":").append_uint(STATE.frame_events.get());
    row.append_text(":").append_hex64(STATE.frame_hash.get()).append_text(":").append_hex64(results);
    let mut k = 1u32;
    while !row.is_empty() && row.len() < capacity && k <= c_api::slot_count() && k as usize <= PILOT_SLOTS {
        let player_at = if k == 1 { c_api::p1_player() } else { c_api::slot_player(k) };
        let (mut activity, mut target) = (0i32, 0u64);
        if !player_at.is_null() {
            activity = player_at.offset(player::ACTIVITY).read::<i32>().unwrap_or(0);
            target = player_at.offset(player::proposed::SOFT_TARGET).read::<u64>().unwrap_or(0);
        }
        if k == 1 {
            target_trace_note(tick, target);
        }
        if target != 0 {
            let object = natives_apply::component(target);
            if object.is_null() || alive_of(object) == 0 {
                target = 0;
            }
        }
        row.append_text(if k == 1 { "|" } else { "," }).append_int(activity).append_text("/");
        row.append_hex_u64(target);
        if row.len() >= capacity {
            return 0;
        }
        let ship = if c_api::slot_resolved(k - 1) { c_api::slot_object(k - 1) } else { Address::NULL };
        if c_api::families() & (family::AUTOPILOT | family::DOCK | family::WEAPONS) != 0 {
            // autopilot on (the bank's target), the ship's active groups
            let autopilot = autopilot_of(k);
            let mut groups = [-2i32, -2];
            if !ship.is_null() {
                let mut bytes = [0u8; 8];
                if ship.offset(defensible::ACTIVE_WEAPON_GROUPS).read_into(&mut bytes) {
                    groups = [0, 1]
                        .map(|i| i32::from_ne_bytes(bytes[i * 4..i * 4 + 4].try_into().expect("group")));
                }
            }
            row.append_text("/").append_int(i32::from(autopilot != 0)).append_text("/");
            row.append_int(groups[0]).append_text(".").append_int(groups[1]);
            if row.len() >= capacity {
                return 0;
            }
        }
        if c_api::families() & family::FLIGHT != 0 {
            // the flight family: the player's flight assist, its ship's drones armed (types 2, 1, 3)
            let assist = if player_at.is_null() {
                0
            } else {
                player_at.offset(player::ASSIST_ACTIVITY).read::<u8>().unwrap_or(0)
            };
            let mut drones = [0u8; 3];
            if !ship.is_null() && !ship.offset(defensible::DRONES_ARMED).read_into(&mut drones) {
                drones = [0; 3];
            }
            row.append_text("/f").append_uint(u32::from(assist != 0)).append_text(".");
            row.append_uint(u32::from(drones[0] != 0)).append_uint(u32::from(drones[1] != 0));
            row.append_uint(u32::from(drones[2] != 0));
            if row.len() >= capacity {
                return 0;
            }
        }
        k += 1;
    }
    let n = row.len();
    if n > 0 && n < capacity { n as i32 } else { 0 }
}
