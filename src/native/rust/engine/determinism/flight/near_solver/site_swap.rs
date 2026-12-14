//! The call site of the solver in the steering step: its displacement swapped by compare-and-swap, the view of X4's
//! bytes other modules' pins see, and the restore at the stop (C: nsolv_rel, nsolv_swap, nsolv_overlaps,
//! nsolv_unpatch_copy, nsolv_restore).
use x4::data::navigation_agent::site::UPDATE_FLIGHT_CALL_SOLVE as SITE;
use x4::thread::WAIT_SIGNALLED;
use x4::{CText, Ordering::SeqCst};

use super::super::own_solver::target_address;
use super::c_api;
use super::state::STATE;

/// Milliseconds the stop waits for our thread.
const STOP_WAIT_MS: u32 = 2000;

/// The call site's address now (C's X4P(NSOLV_SITE)).
pub fn site_address() -> usize {
    x4::image::address(SITE.rva).value()
}

/// The stub page's address, 0 when none.
pub fn page_address() -> usize {
    STATE.page.get().and_then(|page| page.address_at(0)).map_or(0, |start| start.value())
}

/// The call's rel32 to `target` (C's nsolv_rel: the difference cut to 32 bits).
pub fn rel(target: usize) -> i32 {
    (target as isize).wrapping_sub(site_address() as isize + 5) as i32
}

/// The call's displacement from one target to another by view_points' compare-and-swap (C's nsolv_swap).
pub fn swap(expected: usize, value: usize) -> bool {
    c_api::swap_call_rel(SITE.rva + 1, rel(expected).to_le_bytes(), rel(value).to_le_bytes())
}

/// `bytes` bytes at `source` cover part of our displacement (C's nsolv_overlaps).
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if !STATE.installed.is_set() || x4::image::base().is_null() || source == 0 {
        return false;
    }
    let s = site_address() + 1;
    s < source.wrapping_add(bytes) && s + 4 > source
}

/// X4's displacement put into a copy of `copy.len()` bytes read at `source`, where it covers ours (C's
/// nsolv_unpatch_copy).
pub fn unpatch_copy(source: usize, copy: &mut [u8]) {
    let bytes = copy.len();
    if !overlaps(source, bytes) {
        return;
    }
    let rel = rel(target_address()).to_le_bytes();
    let s = site_address() + 1;
    for (k, byte) in rel.iter().enumerate() {
        if s + k >= source && s + k < source.wrapping_add(bytes) {
            copy[s + k - source] = *byte;
        }
    }
}

/// At the stop: disarmed, X4's call back, our thread stopped and its handles closed once it ended in time (C's
/// nsolv_restore).
pub fn restore() {
    STATE.armed.set(false);
    if STATE.installed.is_set() && swap(page_address(), target_address()) {
        STATE.installed.set(false);
        if STATE.failed.load(SeqCst) == 0 {
            STATE.stage.set(CText::of(c"restored"));
        }
    }
    let th = &STATE.thread;
    if let Some(thread) = th.handle.get() {
        STATE.stop.swap(1, SeqCst);
        if let Some(event) = th.event.get() {
            event.set();
        }
        if thread.wait(STOP_WAIT_MS) == WAIT_SIGNALLED {
            thread.close();
            if let Some(event) = th.event.get() {
                event.close();
            }
            th.handle.set(None);
            th.event.set(None);
        }
    }
}
