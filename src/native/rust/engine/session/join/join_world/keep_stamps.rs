//! During T+1, a listed controller must look refreshed while X4 propagates the cache flags.
//! Admission publishes the sorted list. The callback and interlocked counters are shared with C.

use x4::{Address, image};

use super::agent_state::CONTROLLER;
use super::c_api as c;
use super::x4_needs::{KS_SELECTOR, NAV_CURSOR};

/// Search the admission's ordered controller addresses for the first possible match.
pub fn listed(controller: Address) -> bool {
    let (mut lo, mut hi) = (0, c::ks_n.get());
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        if c::ks_at_c(mid).value() < controller.value() {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    lo < c::ks_n.get() && c::ks_at_c(lo) == controller
}

/// Select a cursor to hold, counting a listed controller even when no hold is needed.
fn hold(object: Address) -> Option<(Address, u32, u32)> {
    if object.is_null() || c::ks_n.get() == 0 || c::ks_step_c() != c::issued_step_c() {
        return None;
    }
    let controller = c::reader().read::<Address>(object.offset(CONTROLLER))?;
    if controller.is_null() || !listed(controller) {
        return None;
    }
    let bank = image::address(KS_SELECTOR).load_plain::<u32>();
    c::ks_seen_c();
    if bank > 1 {
        return None;
    }
    let at = controller.offset(NAV_CURSOR);
    let cursor = c::reader().read::<u32>(at)?;
    (cursor != bank).then_some((at, cursor, bank))
}

/// Call PropagateCacheFlags exactly once. Preserve a cursor change made during the call.
pub fn propagate(object: Address, view: u32, flags: Address) {
    c::pcf_called_c();
    let Some((at, cursor, bank)) = hold(object) else {
        c::pcf_call_c(object, view, flags);
        return;
    };
    at.store_plain(bank);
    c::pcf_call_c(object, view, flags);
    if at.load_plain::<u32>() == bank {
        at.store_plain(cursor);
    }
    c::ks_kept_c();
}
