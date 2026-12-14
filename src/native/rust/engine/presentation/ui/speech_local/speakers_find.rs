//! Whose a line or a request is: a speaker's noted owner, and the requesting player.
use x4::Address;
use x4::data::entity_speak_data as speak;

use super::c_api;
use super::state::STATE;

/// The owner noted for a speak data's entity; 0 for every other one (C: spl_speaker_owner).
pub fn speaker_owner(data: Address) -> u32 {
    if data.is_null() {
        return 0;
    }
    let id = match data.offset(speak::ENTITY_ID).read::<u64>() {
        Some(id) if id != 0 => id,
        _ => return 0,
    };
    STATE.lines.speakers.iter().find(|s| s.id.get() == id).map_or(0, |s| s.owner.get())
}

/// Whose a request to speak is: the player whose own cue's frame runs, else the player whose input feedback runs,
/// else the player 2..N whose scope is open (in slot k's scope X4's player is player k) (C: spl_request_slot).
pub fn request_slot() -> u32 {
    let cue = c_api::cue_slot();
    if cue != 0 {
        return cue;
    }
    let input = STATE.lines.input_owner.get();
    if input != 0 {
        return input;
    }
    let scope = c_api::scope_slot();
    if (2..=c_api::SLOTS).contains(&scope) { scope } else { 0 }
}
