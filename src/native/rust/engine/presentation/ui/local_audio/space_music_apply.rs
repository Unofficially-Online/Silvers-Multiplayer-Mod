//! Every gate frame on a client of slot k >= 2: player k's space music, when it changed, started as X4's
//! vfunc113 starts it (through the music call's own trampoline, so this client's filter does not see it).
use core::sync::atomic::Ordering;

use x4::guard::{self, Filter};
use x4::{Address, CText, gate};

use super::c_api;
use super::space_music_find::space_music;
use super::state::STATE;
use super::types::{MODE_SPACE, MUSIC_EMPTY};

/// The frame's space music for this client's own slot k >= 2 (C: laud_frame).
pub fn frame() {
    let slot = c_api::own_slot();
    if STATE.installed.get() == 0
        || STATE.on.get() == 0
        || STATE.walk_off.get() != 0
        || !gate::active()
        || !(2..=c_api::PLAYER_SLOTS).contains(&slot)
    {
        return;
    }
    let player = c_api::slot_player(slot);
    if player.is_null() {
        return;
    }
    let id = match guard::catch(Filter::AccessViolation, || space_music(player)) {
        Ok(id) => id,
        Err(_) => {
            STATE.walk_faults.fetch_add(1, Ordering::SeqCst);
            STATE.walk_off.set(1);
            STATE.why.set(CText::of(c"walk_fault"));
            return;
        }
    };
    if id == 0 || id == MUSIC_EMPTY || id == STATE.last.get() {
        return;
    }
    let music_state = match STATE.functions.get().music_state.read::<usize>() {
        Some(music_state) if music_state != 0 => Address::new(music_state),
        _ => return,
    };
    STATE.last.set(id);
    STATE.spaces.fetch_add(1, Ordering::SeqCst);
    c_api::music_original(music_state, MODE_SPACE, &id);
}
