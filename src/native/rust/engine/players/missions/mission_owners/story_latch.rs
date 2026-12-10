//! A start's story: gate.mpp_story(k, path) makes the static cue with that path slot k's from its next frame on
//! (inside slot k's call scope, one cue per ask); gate.mpp_story(0) ends the ask.
use x4::Address;
use x4::data::cue;

use super::c_api::{self, PATH_TEXT_BYTES, sample_u64};
use super::claims_set;
use super::owners_find::{is_cue_at, owner_of};
use super::state::{STATE, count};
use super::types::SLOTS_U32;

/// A path character as cue_encode leaves it.
fn path_char(c: u8) -> bool {
    c.is_ascii_alphanumeric() || c == b'_' || c == b'.'
}

/// Ask (k, path) or end the ask (k 0: true when its cue was claimed or nothing was asked) (mpp_story).
pub fn story(k: u32, path: Option<&[u8]>) -> bool {
    if k == 0 {
        let claimed = STATE.story_missed.get() == 0;
        STATE.story_slot.set(0);
        STATE.story_key.set(0);
        STATE.story_missed.set(0);
        return claimed;
    }
    let path = path.unwrap_or_default();
    let n = path.len();
    if c_api::armed() == 0
        || !(2..=SLOTS_U32).contains(&k)
        || c_api::scope_slot() != k
        || n == 0
        || n >= PATH_TEXT_BYTES
    {
        return false;
    }
    if !path.iter().all(|&c| path_char(c)) {
        return false;
    }
    STATE.story_key.set(c_api::key_of(path));
    STATE.story_slot.set(k);
    STATE.story_missed.set(1);
    count(&STATE.counts.story_asked);
    true
}

/// The frame that answers an ask: its cue has the asked path and is nobody's yet (mpp_story_frame).
pub fn story_frame(cue_at: Address, scope: u32) {
    if scope != STATE.story_slot.get()
        || c_api::frame_present() == 0
        || c_api::frame_owner() != STATE.story_key.get()
    {
        return;
    }
    if !is_cue_at(cue_at) {
        return;
    }
    let id = match sample_u64(cue_at.offset(cue::ID)) {
        Some(id) if id != 0 => id,
        _ => return,
    };
    if owner_of(id) == 0 && claims_set::claim_id(STATE.story_slot.get(), id) {
        STATE.story_missed.set(0);
        count(&STATE.counts.story_claimed);
    }
    STATE.story_slot.set(0);
    STATE.story_key.set(0);
}
