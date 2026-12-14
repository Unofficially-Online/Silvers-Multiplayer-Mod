//! The zone tests: of a kind the stock lookup takes, active in the published view, in its sector (the
//! simulation's answer), destroyed; the reference a slot store takes.
use x4::data::component;
use x4::{Address, Ordering};

use super::c_api::is_class;
use super::state::STATE;
use super::types::{
    CLASS_SECTOR, CLASS_SKIPPED, CLASS_ZONE, DESTROYED, REF_COUNT, REF_STATE, VIEW_ACTIVE, VIEW_BANK_STRIDE,
    VIEW_REMOVED,
};

/// The stock lookup's class tests of a zone: a zone (0x6d) and not of the kind it skips (0x33).
pub fn zone_kind_ok(zone: Address) -> bool {
    is_class(zone, CLASS_ZONE) && !is_class(zone, CLASS_SKIPPED)
}

/// 0x69ed50 with the published view (as the jobs and RunPass read it), whatever thread asks.
pub fn active_view(zone: Address) -> bool {
    if zone.is_null() {
        return false;
    }
    let Some(flags) = zone.offset(component::FLAGS).read::<u32>() else {
        return false;
    };
    if flags & DESTROYED != 0 {
        return false;
    }
    let Some(index) = x4::image::read_global::<u32>(&component::global::VIEW_CACHE_INDEX) else {
        return false;
    };
    if index > 3 {
        return false;
    }
    let bank = component::VIEW_BANK_FLAGS + index as usize * VIEW_BANK_STRIDE;
    let Some(view) = zone.offset(bank).read::<u32>() else {
        return false;
    };
    view & VIEW_REMOVED == 0 && view & VIEW_ACTIVE != 0
}

/// The sector a zone is in (the simulation's answer); NULL before its AddTempZoneEvent connects it, or once
/// it is destroyed. The same on every client at the same step, whatever each one has drawn.
pub fn live_sector(zone: Address) -> Address {
    if zone.is_null() || destroyed(zone) {
        return Address::new(0);
    }
    let parent = zone.offset(component::PARENT.offset).read::<usize>().map_or(Address::new(0), Address::new);
    if parent.is_null() || !is_class(parent, CLASS_SECTOR) {
        return Address::new(0);
    }
    parent
}

/// In a sector already (C's tz_attached).
pub fn attached(zone: Address) -> bool {
    !live_sector(zone).is_null()
}

/// Active for the slot and the grant: in the published view natively, in its sector with live.
pub fn is_active(zone: Address) -> bool {
    if STATE.live.on.get() != 0 { attached(zone) } else { active_view(zone) }
}

/// The reference a slot store takes (0xe911a9..0xe911bd).
pub fn addref(zone: Address) {
    zone.offset(REF_STATE).compare_exchange_i32(1, 2);
    zone.offset(REF_COUNT).increment_i32();
}

/// No zone, unreadable flags or the destroyed flag.
pub fn destroyed(zone: Address) -> bool {
    if zone.is_null() {
        return true;
    }
    zone.offset(component::FLAGS).read::<u32>().is_none_or(|flags| flags & DESTROYED != 0)
}

/// The sector's runtime ID at +8 (None: no sector or unreadable).
pub fn runtime_of(sector: Address) -> Option<u64> {
    if sector.is_null() { None } else { sector.offset(8).read::<u64>() }
}

/// The interlocked add C's `InterlockedIncrement64` does on a counter.
pub fn bump(counter: &x4::AtomicI64) -> i64 {
    counter.fetch_add(1, Ordering::SeqCst) + 1
}
