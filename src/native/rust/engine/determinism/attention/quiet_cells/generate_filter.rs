//! X4's generation call for a cell entry, or not: a quiet entry is skipped (or, in check mode, compared before
//! and after X4's call) (C's qc_generate, called by the region camera's stub of X4's call, region thread).
use core::sync::atomic::Ordering::{Relaxed, SeqCst};

use x4::Address;

use super::c_api::{self, GenerateFn, ResultWord};
use super::entries_verify;
use super::quiet_resolve;
use super::state::STATE;
use super::types::mode;

/// X4's call as the stub received it.
pub struct Call {
    /// X4's own function (or the test's).
    pub native: Option<GenerateFn>,
    /// The cell entry.
    pub entry: Address,
    /// The camera's position (four floats).
    pub centre: Address,
    /// X4's list argument.
    pub list: Address,
    /// The sector.
    pub sector: Address,
    /// The cluster's region list {begin, end}.
    pub regions: Address,
    /// The entry's level key.
    pub size: u32,
    /// X4's flag.
    pub flag: u8,
}

/// True when the caller must not call X4 itself: the entry was skipped (result 0) or X4 was called here in check
/// mode (its answer in `result`). False: the caller calls X4. `reader`: the pass's view cache registration is held.
pub fn generate_filter(call: &Call, reader: bool, result: ResultWord) -> bool {
    if STATE.mode.get() == mode::OFF || STATE.fault.load(Relaxed) != 0 {
        return false;
    }
    if !reader {
        STATE.no_reader.fetch_add(1, SeqCst);
        return false;
    }
    // One pass at a time reads the regions' table (the region thread's); a second thread's call is X4's.
    if STATE.busy.compare_exchange(0, 1, SeqCst, SeqCst).is_err() {
        STATE.contended.fetch_add(1, SeqCst);
        return false;
    }
    STATE.asked.fetch_add(1, SeqCst);
    let quiet = quiet_resolve::entry_quiet(call.entry, call.centre, call.regions, call.size as i32);
    STATE.busy.swap(0, SeqCst);
    if quiet { &STATE.quiet } else { &STATE.active }.fetch_add(1, SeqCst);
    if STATE.mode.get() == mode::SKIP {
        if !quiet {
            return false;
        }
        STATE.skipped.fetch_add(1, SeqCst);
        result.set(0);
        return true;
    }
    let before = entries_verify::entry_snapshot(call.entry);
    result.set(c_api::generate_native(call));
    let after = entries_verify::entry_snapshot(call.entry);
    let same = entries_verify::snapshots_same(&before, &after);
    if quiet && !same {
        STATE.bad.fetch_add(1, SeqCst);
        let _ = STATE.fault.compare_exchange(0, 1, SeqCst, SeqCst);
    }
    if !quiet && same {
        STATE.active_same.fetch_add(1, SeqCst);
    }
    true
}
