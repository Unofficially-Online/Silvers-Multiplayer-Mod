//! AI frames of a slot's own entities (native_gate_missions_per_player_ai_frames): an AI frame whose entity is
//! slot k's player, a child of it, or aboard the ship slot k is seated in (k >= 2) runs in slot k's scope with
//! slot k's faction; slot 1's own only show for slot 1. A scope that cannot open now is not asked for.
use x4::data::{ai_script_context, component};
use x4::{Address, CText};

use super::c_api::{self, script_u64};
use super::faction_apply::faction_enter;
use super::slot1_active_apply::a1_enter;
use super::state::{STATE, count};
use super::types::{
    AI_ABOARD_DEPTH, FRAME_AI_SHOW, FRAME_AI_SHOW_SHIFT, FRAME_FACTION, FRAME_SLOT_BITS, SLOTS_U32,
};

/// The address of X4's AI script context vtable (C's `X4P(SCRIPT_RNG_AI_VT)`).
fn context_vtable() -> u64 {
    x4::image::address(ai_script_context::global::VTABLE.rva).value() as u64
}

/// The slot (2..N) seated in `ship` (its player flies it), else 0 (mpp_ai_seat_of).
fn seat_of(ship: u64) -> u32 {
    if ship == 0 {
        return 0;
    }
    (2..=SLOTS_U32)
        .find(|&i| {
            !c_api::slot_player(i).is_null()
                && c_api::slot_seated(i) != 0
                && c_api::slot_walking(i) == 0
                && c_api::slot_ship(i).value() as u64 == ship
        })
        .unwrap_or(0)
}

/// The first slot from `k` on whose player is `entity`, else 0.
fn player_slot(from: u32, entity: u64) -> u32 {
    (from..=SLOTS_U32)
        .find(|&i| {
            let player = c_api::slot_player(i);
            !player.is_null() && player.value() as u64 == entity
        })
        .unwrap_or(0)
}

/// The slot (2..N) whose player is this AI script context's entity or that entity's parent, or whose seated ship
/// the entity is aboard; 0 none (mpp_ai_slot_of).
pub fn slot_of(context: Address) -> u32 {
    let Some(first) = (2..=SLOTS_U32).find(|&k| !c_api::slot_player(k).is_null()) else {
        return 0; // no slot 2..N has a player: nothing is read
    };
    if context.is_null() {
        return 0;
    }
    if script_u64(context) != Some(context_vtable()) {
        return 0;
    }
    let entity = match script_u64(context.offset(ai_script_context::ENTITY)) {
        Some(entity) if entity != 0 => entity,
        _ => return 0,
    };
    let k = player_slot(first, entity);
    if k != 0 {
        return k;
    }
    let parent_at = |object: u64| script_u64(Address::new(object as usize).offset(component::PARENT.offset));
    let mut parent = match parent_at(entity) {
        Some(parent) if parent != 0 => parent,
        _ => return 0,
    };
    let k = player_slot(first, parent);
    if k != 0 {
        return k;
    }
    let mut depth = 1;
    while parent != 0 && depth <= AI_ABOARD_DEPTH {
        let seat = seat_of(parent);
        if seat != 0 {
            count(&STATE.counts.ai_aboard);
            return seat;
        }
        match parent_at(parent) {
            Some(up) if up != parent => parent = up,
            _ => break,
        }
        depth += 1;
    }
    0
}

/// What a player's own AI scripts show is that player's: slot k's frames on the stack (mpp_ai_show_enter).
fn show_enter(k: u32) -> u32 {
    if !(1..=SLOTS_U32).contains(&k) || c_api::slot_frame_thread() == 0 {
        return 0;
    }
    STATE.ai_show_depth.bump_at(k as usize);
    count(if k == 1 { &STATE.counts.ai_show1_frames } else { &STATE.counts.ai_show_frames });
    FRAME_AI_SHOW | (k << FRAME_AI_SHOW_SHIFT)
}

/// ...and their end, by the frame's code (mpp_ai_show_leave).
pub fn show_leave(code: u32) {
    let k = (code >> FRAME_AI_SHOW_SHIFT) & FRAME_SLOT_BITS;
    if (1..=SLOTS_U32).contains(&k) && STATE.ai_show_depth.at(k as usize) != 0 {
        let depth = STATE.ai_show_depth.at(k as usize);
        STATE.ai_show_depth.set_at(k as usize, depth - 1);
    }
}

/// This AI script context's entity is X4's own player or a child of it (its ship computer) (mpp_ai_slot1_of).
fn slot1_of(context: Address) -> bool {
    let p1 = c_api::slot_p1();
    if p1.is_null() || context.is_null() || script_u64(context) != Some(context_vtable()) {
        return false;
    }
    let entity = match script_u64(context.offset(ai_script_context::ENTITY)) {
        Some(entity) if entity != 0 => entity,
        _ => return false,
    };
    if entity == p1.value() as u64 {
        return true;
    }
    script_u64(Address::new(entity as usize).offset(component::PARENT.offset)) == Some(p1.value() as u64)
}

/// Walk an AI entity's parents, bounded exactly like the seated-ship check.
fn command_of(context: Address) -> u32 {
    if STATE.counts.cmd_notes.load(x4::Ordering::SeqCst) == 0
        || context.is_null()
        || script_u64(context) != Some(context_vtable())
    {
        return 0;
    }
    let Some(mut entity) = script_u64(context.offset(ai_script_context::ENTITY)) else { return 0 };
    for _ in 0..=AI_ABOARD_DEPTH {
        if entity == 0 {
            break;
        }
        let object = Address::new(entity as usize);
        let slot = super::commands::slot_of(object);
        if slot != 0 {
            return slot;
        }
        let Some(parent) = script_u64(object.offset(component::PARENT.offset)) else { break };
        if parent == entity {
            break;
        }
        entity = parent;
    }
    0
}

/// An AI frame begins (script_rng_enter): its code for frame_leave (mpp_ai_frame_enter).
pub fn frame_enter(context: Address) -> u32 {
    let a1 = a1_enter(false);
    enter_slot(context) | a1
}

/// Slot k's scope and faction for a frame of its own entities, as it can be opened now
/// (mpp_ai_frame_enter_slot).
fn enter_slot(context: Address) -> u32 {
    if c_api::armed() == 0 || STATE.ai_on.get() == 0 {
        return 0;
    }
    let k = slot_of(context);
    // Slot 1's own: only what it shows.
    if k < 2 {
        if c_api::scope_slot() != 0 {
            return 0;
        }
        if slot1_of(context) {
            return show_enter(1);
        }
        let slot = if c_api::slot_frame_thread() != 0 { command_of(context) } else { 0 };
        if slot == 0 {
            return 0;
        }
        STATE.cmd_show_depth.bump_at(slot as usize);
        count(&STATE.counts.cmd_frames);
        return super::commands::SHOW | (slot << FRAME_AI_SHOW_SHIFT);
    }
    count(&STATE.counts.ai_frames);
    let scope = c_api::scope_slot();
    if scope == k {
        count(&STATE.counts.ai_inside);
        let faction = if faction_enter(k) { FRAME_FACTION } else { 0 };
        return faction | show_enter(k);
    }
    if scope != 0 {
        count(&STATE.counts.ai_conflicts);
        return 0;
    }
    if c_api::slot_length(k) == 0
        || c_api::presentation_open() != 0
        || c_api::reentry_clear() == 0
        || c_api::slot_scope_begin(k, CText::of(c"ai_frame")) == 0
    {
        count(&STATE.counts.ai_refused);
        return 0;
    }
    count(&STATE.counts.ai_entered);
    let faction = if faction_enter(k) { FRAME_FACTION } else { 0 };
    k | faction | show_enter(k)
}
