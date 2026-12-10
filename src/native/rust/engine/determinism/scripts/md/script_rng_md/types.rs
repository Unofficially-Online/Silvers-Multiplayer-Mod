//! Script RNG MD checks' constants and X4's check as the scope calls it.
use x4::c::Opaque;
use x4::data::{cue, md_scheduler};

/// The rewritten calls (C's MD_TIMED_SITES).
pub const SITES: usize = 3;
/// Our thunk slot the calls are aimed at (C's MD_TIMED_THUNK).
pub const THUNK_SLOT: u32 = 2016;
/// The calls in MDScheduler_Update (timed), Cue_EnterWaiting and Cue_RaiseCueEvent (listeners) (C's md_timed_site).
pub const SITE_RVAS: [u32; SITES] = [
    md_scheduler::site::UPDATE_CHECK_CONDITIONS_CALL.rva,
    cue::site::ENTER_WAITING_CHECK_CONDITIONS_CALL.rva,
    cue::site::RAISE_CUE_EVENT_CHECK_CONDITIONS_CALL.rva,
];
/// A call instruction's length: its return address is the site plus this.
pub const CALL_BYTES: usize = 5;
/// The script RNG's source of a timed check (C's SR_TIMED).
pub const SOURCE_TIMED: u32 = 6;
/// The script RNG's source of a cue entering its waiting state (C's SR_WAIT).
pub const SOURCE_WAIT: u32 = 7;
/// The script RNG's source of a raised cue event's listener (C's SR_RAISE).
pub const SOURCE_RAISE: u32 = 8;
/// The source of each call (C's md_timed_source).
pub const SOURCES: [u32; SITES] = [SOURCE_TIMED, SOURCE_WAIT, SOURCE_RAISE];
/// The script RNG's MD bit in its mask (C's SCRIPT_RNG_MD).
pub const MASK_MD: u32 = 2;
/// X4's handler as a scope runs it (C's script_rng_event_fn): the cue, three registers passed through, the answer.
pub type EventFn = extern "C" fn(Opaque, Opaque, Opaque, Opaque) -> usize;
