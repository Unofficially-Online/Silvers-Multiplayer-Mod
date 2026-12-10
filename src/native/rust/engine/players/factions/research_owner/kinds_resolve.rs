//! Whether a slot's faction is its own or X4's player faction, and which notices stay a slot's own.
use x4::Ordering;

use super::c_api;
use super::state::STATE;
use super::types::{KIND_OWN, KIND_SHARED, KIND_UNKNOWN, LAST_SLOT, NOTICE_COUNT};

/// Slot k's kind (KIND_OWN or KIND_SHARED); unreadable: the last known (rsch_kind_of).
pub fn kind_of(k: u32) -> u8 {
    if !(2..=LAST_SLOT).contains(&k) {
        return KIND_UNKNOWN;
    }
    let faction = c_api::faction(k);
    let canonical = c_api::canonical();
    if !faction.is_null() && !canonical.is_null() {
        STATE.kind.set_at(k as usize, if faction != canonical { KIND_OWN } else { KIND_SHARED });
    }
    STATE.kind.at(k as usize)
}

/// An event of this type on slot k's player, inside slot k's scope: true when only slot k's own cues get it
/// (rsch_event_private).
pub fn event_private(k: u32, event_type: u32) -> bool {
    if !STATE.armed.is_set() || !STATE.notices_ok.is_set() || kind_of(k) != KIND_OWN {
        return false;
    }
    for i in 0..NOTICE_COUNT {
        if c_api::notice_type(i) == event_type {
            STATE.private.fetch_add(1, Ordering::SeqCst);
            return true;
        }
    }
    false
}
