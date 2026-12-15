//! X4MP_LOAD_TRAFFIC_ONCE (default ON; =0 turns it off): during a snapshot load X4's mass-traffic switch-on
//! pass retries one network until its 30 s budget while the navigation builder waits for our first-join
//! signal. From the load request to the first join (or a stop) the pass's exit condition becomes a jump to
//! the same exit, so each network gets one attempt and the rest switch on in play. Pins read the patched
//! word as X4's.
use x4::{CText, gate};

use super::c_api;
use super::state::PARTS;
use super::types::group;
use super::x4_needs::traffic_once::{CONDITIONAL, ONCE, SITE};

/// The last load request's outcome (C's rc_lt_why; 0: none yet).
mod why {
    /// The switch is off, or this latch already took its one patch.
    pub const OFF: i32 = 1;
    /// Not a boot load on the frame thread, or the word is ours already.
    pub const NOT_BOOT_LOAD: i32 = 2;
    /// The policy group is not armed.
    pub const NO_POLICY: i32 = 3;
    /// Patched.
    pub const PATCHED: i32 = 4;
    /// The word is not X4's.
    pub const FOREIGN: i32 = 5;
}

/// Latch the switch for the next load request (C's rc_lt_prepare; the policy group's arm calls it).
pub fn prepare() {
    let mut value = [0u8; 4];
    let length = x4::net::environment_variable(c"X4MP_LOAD_TRAFFIC_ONCE", &mut value);
    PARTS.lt_prepared.set(x4::c::flag(!(length == 1 && value[0] == b'0'))); // default ON; =0 off
}

/// At the load request: take the word once per latch when the policy group is armed (C's rc_lt_begin).
/// Only the exact word is compared: other modules' patches inside the pass would fail a whole-pin check.
pub fn begin() {
    PARTS.lt_calls.bump();
    if PARTS.lt_prepared.get() == 0 {
        PARTS.lt_why.set(why::OFF);
        return;
    }
    PARTS.lt_prepared.set(0);
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 1
        || !gate::on_frame_thread()
        || PARTS.lt_patched.get() != 0
    {
        PARTS.lt_why.set(why::NOT_BOOT_LOAD);
        return;
    }
    if PARTS.installed.get() == 0 || PARTS.armed_groups.get() & (1u32 << group::POLICY) == 0 {
        PARTS.lt_why.set(why::NO_POLICY);
        return;
    }
    if !c_api::compare_code(SITE, &CONDITIONAL, &ONCE) {
        PARTS.lt_failures.bump();
        PARTS.lt_why.set(why::FOREIGN);
        return;
    }
    PARTS.lt_patched.set(1);
    PARTS.lt_patches.bump();
    PARTS.lt_why.set(why::PATCHED);
}

/// In a pin's copy our jump reads as X4's JE; another word there fails while it is ours (rc_lt_original).
pub fn original(rva: u32, copy: &mut [u8]) -> bool {
    let size = copy.len() as u32;
    let outside = SITE < rva || SITE.wrapping_add(2) > rva.wrapping_add(size);
    if PARTS.lt_patched.get() == 0 || outside {
        return true;
    }
    let at = (SITE - rva) as usize;
    let word = &mut copy[at..at + 2];
    if word[0] != ONCE[0] || word[1] != ONCE[1] {
        return false;
    }
    word[0] = CONDITIONAL[0];
    true
}

/// At the first join, a stop or a reinstall: X4's JE back; false (a gate failure) when the word is foreign.
pub fn finish() -> bool {
    if PARTS.lt_patched.get() == 0 {
        return true;
    }
    if !c_api::compare_code(SITE, &ONCE, &CONDITIONAL) {
        PARTS.lt_failures.bump();
        return c_api::fail(CText::of(c"traffic_load_restore")) != 0;
    }
    PARTS.lt_patched.set(0);
    PARTS.lt_restores.bump();
    true
}

/// The status row's part: " load_traffic=<prepared>/<patched>/<patches>/<restores>/<failures>
/// why=<why>/<calls>" (one appender per conversion of C's snprintf).
pub fn status(row: &mut x4::Row<'_>) {
    row.append_text(" load_traffic=").append_int(PARTS.lt_prepared.get()).append_text("/");
    row.append_int(PARTS.lt_patched.get()).append_text("/");
    row.append_u64(PARTS.lt_patches.get()).append_text("/");
    row.append_u64(PARTS.lt_restores.get()).append_text("/");
    row.append_u64(PARTS.lt_failures.get());
    row.append_text(" why=").append_int(PARTS.lt_why.get()).append_text("/");
    row.append_u64(PARTS.lt_calls.get());
}
