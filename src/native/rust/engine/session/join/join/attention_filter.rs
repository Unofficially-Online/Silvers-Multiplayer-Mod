//! ATTN set's due events (join_world's join_attn_reconcile): a counting pass remembers the events due before the
//! attention calls; the second pass swaps every due event the count did not see (what the calls queued) for a
//! stand-in and destroys it, unless the session's EVQT names its source with that class due at T (kept).
use x4::data::{component, event_queue_node};
use x4::{Address, image};

use super::c_api::{self, owner_key, reader};
use super::dues_find;
use super::events_hold::{Visit, Walk, walk_due};

/// Whether the counting pass saw `event` (C's binary search of the sorted join_attn_seen).
fn was_seen(event: Address) -> bool {
    let (mut lo, mut hi) = (0u32, c_api::attn_seen_count());
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        if c_api::attn_seen_at(mid).value() < event.value() {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    lo < c_api::attn_seen_count() && c_api::attn_seen_at(lo) == event
}

/// Whether the session's EVQT names the due event's source (by its runtime ID's portable key) with its class due at
/// `now`.
fn session_keeps(source: Address, vtable: Address, now: f64) -> bool {
    let runtime = reader().read::<u64>(source.offset(component::RUNTIME_ID.offset)).unwrap_or(0);
    let mut klass: u32 = 0;
    let portable = if runtime != 0 { owner_key(runtime, &mut klass) } else { 0 };
    portable != 0 && dues_find::session_due(portable, image::rva900_of(vtable) as u32, now)
}

/// C's join_attn_events_drop: with `count_only` the due events remembered (stand-ins apart) and counted; else every
/// due event the count did not see destroyed (counted) or kept (`kept` raised). The command queue is flushed first.
pub fn events_drop(count_only: bool, mut kept: Option<&mut u64>) -> u64 {
    let now = f64::from_bits(c_api::rx_game_bits());
    if c_api::bootev_native() {
        c_api::queue_flush(); // the queued posts first
    }
    if count_only {
        c_api::attn_seen_restart();
    }
    let standin_vtable = c_api::standin_vtable();
    let mut out: u64 = 0;
    let walk = walk_due(now, |due| {
        if due.vtable == standin_vtable {
            return Visit::Next;
        }
        if count_only {
            out = out.wrapping_add(1);
            return if c_api::attn_seen_push(due.event) { Visit::Next } else { Visit::Stop };
        }
        if was_seen(due.event) {
            return Visit::Next;
        }
        if session_keeps(due.source, due.vtable, now) {
            if let Some(kept) = kept.as_deref_mut() {
                *kept = kept.wrapping_add(1);
            }
            return Visit::Next;
        }
        let standin = c_api::standin_new();
        if standin.is_null() {
            return Visit::Stop;
        }
        due.entry.offset(event_queue_node::EVENT).store_plain(standin);
        c_api::event_destroy(due.event);
        out = out.wrapping_add(1);
        Visit::Next
    });
    match walk {
        Walk::NoSchedule => {
            if !count_only {
                c_api::attn_seen_free();
            }
            return 0;
        }
        Walk::Stopped => return out,
        Walk::Done => {}
    }
    if !count_only {
        c_api::attn_seen_free();
    } else if c_api::attn_seen_count() > 1 {
        c_api::attn_seen_sort();
    }
    out
}
