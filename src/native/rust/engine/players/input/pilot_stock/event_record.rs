//! The capture's list of events (C: pilot_stock/record_event.h): each id this client's dispatch records goes
//! into the tick being captured, in dispatch order; a tick with more than EVENTS_MAX events stops the session
//! ("stock_overflow"). The tick being captured (pstk_build) and the counters are still C's state.
use core::ffi::c_uint;

use super::c_api::{
    build_count, build_count_set, build_event_id_set, build_event_kind_set, build_event_value_set,
    count_overflow, count_recorded, fail_overflow, max_events, max_events_set,
};
use super::types::EVENTS_MAX;

/// Adds the event (kind, id, value) to the tick being captured; false when the tick is full, which fails the
/// session closed (C: pstk_record_event).
pub fn record_event(kind: c_uint, id: c_uint, value: u32) -> bool {
    let count = build_count();
    if count as usize >= EVENTS_MAX {
        count_overflow();
        fail_overflow();
        return false;
    }
    build_count_set(count + 1);
    build_event_kind_set(count, kind as u8); // C's (unsigned char) cast
    build_event_id_set(count, id as u16); // C's (uint16_t) cast
    build_event_value_set(count, value);
    let events = i64::from(count + 1);
    if events > max_events() {
        max_events_set(events);
    }
    count_recorded();
    true
}
