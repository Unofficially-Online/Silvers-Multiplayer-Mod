//! Diagnostic rows of X4's answers in a slot's scope: the first ask of each kind, slot, sector and cue, reads only
//! (C's vsc_ask_note in view_scenes/rows.h). Frame thread, inside a slot's scope.
use core::sync::atomic::{Ordering, fence};

use x4::Address;
use x4::data::component;

use super::c_api::{self, PILOT_SLOTS};
use super::state::STATE;
use super::types::*;

/// The runtime ID of an X4 object, 0 for none or unreadable (C's vsc_id_of).
pub fn id_of(object: Address) -> u64 {
    if object.is_null() {
        return 0;
    }
    object.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0)
}

/// The running script's cue name, "-" without one (C's script_rng_current test).
fn cue_text() -> &'static [u8] {
    match c_api::script_cue().bytes() {
        Some(name) if !name.is_empty() => name,
        _ => b"-",
    }
}

/// C's `!strncmp(row_cue, cue, CUE_BYTES - 1)`: equal up to the first terminator, at most CUE_BYTES - 1 bytes.
fn cue_matches(row: &[u8; CUE_BYTES], cue: &[u8]) -> bool {
    for (j, &have) in row.iter().enumerate().take(CUE_BYTES - 1) {
        let want = cue.get(j).copied().unwrap_or(0);
        if have != want {
            return false;
        }
        if have == 0 {
            return true;
        }
    }
    true
}

/// X4's answer as the row names it.
fn native_name(scene: Address) -> x4::CText {
    if scene.is_null() {
        x4::CText::of(c"none")
    } else if scene == STATE.a.scene.get() {
        x4::CText::of(c"A")
    } else if scene == STATE.entries[0].scene.get() {
        x4::CText::of(c"B")
    } else {
        x4::CText::of(c"other")
    }
}

/// Note one ask: X4 answered `scene` for `zone` of `sector` in the current slot scope; `home` when that is view
/// point 1's sector (C's vsc_ask_note).
pub fn ask_log(zone: Address, sector: Address, scene: Address, home: bool) {
    let cue = cue_text();
    let id = id_of(sector);
    let home = u32::from(home);
    for i in 0..STATE.ask_count.get() as usize {
        let row = STATE.asks.at(i);
        if row.scope == c_api::scope_slot()
            && row.home == home
            && row.sector == id
            && cue_matches(&row.cue, cue)
        {
            return;
        }
    }
    let count = STATE.ask_count.get() as usize;
    if count >= ASK_ROWS {
        return;
    }
    let mut row = Ask::EMPTY;
    row.tick = c_api::issued_tick();
    row.scope = c_api::scope_slot();
    row.home = home;
    row.zone = id_of(zone);
    row.sector = id;
    row.native = native_name(scene);
    let player = if row.scope <= PILOT_SLOTS { c_api::slot_player(row.scope) } else { Address::NULL };
    row.own = if player.is_null() { 0 } else { id_of(c_api::ancestor(player, SECTOR)) };
    // snprintf("%s"): at most CUE_BYTES - 1 characters, then the terminator.
    let kept = cue.len().min(CUE_BYTES - 1);
    row.cue[..kept].copy_from_slice(&cue[..kept]);
    row.frames = c_api::ask_frames(&mut row.rva);
    STATE.asks.set_at(count, row);
    fence(Ordering::SeqCst);
    STATE.ask_count.bump();
}
