//! The pins of the three callers and of the check, unpatched.
use x4::data::{cue, md_scheduler};
use x4::pin_ok;

/// MDScheduler_Update, Cue_EnterWaiting, Cue_RaiseCueEvent and Cue_CheckConditions hold 9.00's bytes, checked in
/// that order (C's md_timed_pinned).
pub fn pins_verify() -> bool {
    pin_ok(&md_scheduler::function::UPDATE)
        && pin_ok(&cue::proposed::pin::ENTER_WAITING_WHOLE)
        && pin_ok(&cue::proposed::pin::RAISE_CUE_EVENT_WHOLE)
        && pin_ok(&cue::function::CHECK_CONDITIONS)
}
