//! The zone stamp through this module: FindZoneAt's lookup for this client's display leaves the table alone, and a
//! temporary zone it found for a course (this client's GetZoneAt, the objective route's find-or-create) is answered
//! as none in FindZoneAt's slot.
use x4::c::Word;
use x4::data::sector;
use x4::{Address, Ordering, image, os};

use super::callers_resolve::whose;
use super::state::{STATE, is_on};
use super::types::{Answer, Finder};

/// The answer to a stamp of `zone` returning to `from`; `slot` is FindZoneAt's (handed over by the stub; read only
/// when FindZoneAt is the caller and it still holds this zone) (C's tzl_stamp_impl, X4's call left to the caller).
pub fn stamp_filter(from: Address, zone: Address, slot: Option<Word<i64>>) -> Answer {
    if !is_on() || from != image::address(sector::proposed::FIND_ZONE_AT_RETURN_STAMP) {
        return Answer::X4;
    }
    let whose = whose(true);
    if !whose.local && !whose.objective {
        return Answer::X4;
    }
    STATE.counts.stamps_skipped.fetch_add(1, Ordering::SeqCst);
    let course = (whose.local && whose.finder == Finder::ZONE_AT)
        || (whose.objective && whose.finder == Finder::FINDMAKE);
    if let Some(slot) = slot
        && !zone.is_null()
        && slot.get() == zone.value() as i64
        && course
    {
        slot.set(0);
        STATE.counts.found[whose.finder.value() as usize].fetch_add(1, Ordering::SeqCst);
        if whose.finder == Finder::ZONE_AT {
            STATE.handoff.swap(os::thread_id() as i32, Ordering::SeqCst);
        }
    }
    Answer::Own
}
