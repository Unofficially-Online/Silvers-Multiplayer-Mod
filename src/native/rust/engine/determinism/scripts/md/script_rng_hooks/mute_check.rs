//! The join mute: while a hot joiner is between its load and its admission, an MD cue does not hear the event
//! keyword session/join/join.h set (its check is skipped; the cue stays waiting).
use x4::c::Opaque;
use x4::data::script_event_handler;
use x4::{Address, Ordering};

use super::state::STATE;

/// Whether `handler`'s event is the muted keyword; each such cue is counted (C's script_rng_cue_muted).
pub fn cue_muted(handler: Opaque) -> bool {
    let keyword = STATE.mute_keyword.load(Ordering::SeqCst);
    if keyword == 0 || handler.value() == 0 {
        return false;
    }
    let event = Address::new(handler.value()).offset(script_event_handler::EVENT_ID).read::<u32>();
    if event != Some(keyword as u32) {
        return false;
    }
    STATE.muted.fetch_add(1, Ordering::SeqCst);
    true
}
