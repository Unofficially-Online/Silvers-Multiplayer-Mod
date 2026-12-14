//! The zones other code's create=1 requests made, not active yet (the record off: a session without it). A
//! create=1 request for the same sector and position gets that zone, not a second one (other_same=). The
//! table holds a reference to each; an entry goes when its zone is active, after PENDING_TICKS ticks, or at
//! the stop.
use x4::{Address, Ordering};

use super::c_api::{issued, release_ref};
use super::state::STATE;
use super::types::{MODE_ORDER, PENDING, PENDING_TICKS, Pending};
use super::zones_check::{active_view, addref, bump, runtime_of};

/// Takes the spin lock (C's tz_pending_enter).
fn enter() {
    while STATE.pending.lock.compare_exchange(0, 1, Ordering::SeqCst, Ordering::SeqCst).is_err() {}
}

/// Frees the spin lock (C's tz_pending_leave).
fn leave() {
    STATE.pending.lock.swap(0, Ordering::SeqCst);
}

/// The sector's runtime ID and the position's 12 bytes, in 'order' mode only (None: not kept).
fn cell(sector: Address, position: Address) -> Option<(u64, [u32; 3])> {
    if STATE.arm.mode.get() != MODE_ORDER {
        return None;
    }
    let runtime = runtime_of(sector).filter(|&runtime| runtime != 0)?;
    let mut at = [0u32; 3];
    position.read_slice(&mut at).then_some((runtime, at))
}

/// The zone made before for this cell and not active yet, with a reference for the caller; the entries active
/// or too old leave (their references released outside the lock).
pub fn take(sector: Address, position: Address, out: Address) -> Option<i64> {
    if out.is_null() {
        return None;
    }
    let (runtime, at) = cell(sector, position)?;
    let mut gone = [0i64; PENDING];
    let mut n = 0;
    let mut taken = None;
    enter();
    STATE.pending.entries.with_mut(|entries| {
        for p in entries.iter_mut() {
            if p.zone == 0 {
                continue;
            }
            let zone = Address::new(p.zone as usize);
            if active_view(zone) || issued().wrapping_sub(p.tick) > PENDING_TICKS {
                gone[n] = p.zone;
                n += 1;
                *p = Pending::EMPTY;
                continue;
            }
            if taken.is_none() && p.sector == runtime && p.position == at {
                addref(zone);
                taken = Some(p.zone);
            }
        }
    });
    leave();
    for zone in &mut gone[..n] {
        release_ref(zone);
    }
    if let Some(zone) = taken {
        out.store_plain(zone);
    }
    taken
}

/// A zone other code made: kept (with a reference) unless known; a full table evicts its oldest (counted).
pub fn add(sector: Address, position: Address, zone: i64) {
    if zone == 0 {
        return;
    }
    let Some((runtime, at)) = cell(sector, position) else {
        return;
    };
    let mut gone = 0i64;
    enter();
    STATE.pending.entries.with_mut(|entries| {
        let mut slot = None;
        let mut oldest = 0;
        let mut known = false;
        for (i, p) in entries.iter().enumerate() {
            if p.zone == zone {
                known = true;
            }
            if p.zone == 0 {
                if slot.is_none() {
                    slot = Some(i);
                }
            } else if p.tick < entries[oldest].tick || entries[oldest].zone == 0 {
                oldest = i;
            }
        }
        if known {
            return;
        }
        let slot = slot.unwrap_or_else(|| {
            gone = entries[oldest].zone;
            bump(&STATE.pending.evicted);
            oldest
        }); // full: the oldest one goes (counted)
        addref(Address::new(zone as usize));
        entries[slot] = Pending { sector: runtime, tick: issued(), position: at, zone };
    });
    leave();
    if gone != 0 {
        release_ref(&mut gone);
    }
}

/// Every entry out, their references released (at the stop).
pub fn clear() {
    let mut gone = [0i64; PENDING];
    let mut n = 0;
    enter();
    STATE.pending.entries.with_mut(|entries| {
        for p in entries.iter_mut() {
            if p.zone != 0 {
                gone[n] = p.zone;
                n += 1;
                *p = Pending::EMPTY;
            }
        }
    });
    leave();
    for zone in &mut gone[..n] {
        release_ref(zone);
    }
}
