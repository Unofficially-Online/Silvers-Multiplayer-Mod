//! The tail of the GRAVIDAR_OVERLAP row (C: gshadow_status): switches, counters, stage, the census and the verify,
//! then the census's callers as caller (9.00 RVA):thread class:calls:active, up to the room left.
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;

/// The row's part; 0 when the counters do not fit, else snprintf's count of the whole part (C's status_length).
pub fn status(row: &mut Row<'_>) -> i32 {
    let counts = &STATE.counts;
    let watch = &STATE.watch;
    let verify = &STATE.verify;
    row.int("shadow", STATE.installed.raw());
    row.u64("windows", counts.windows.get());
    row.i64("lookups", counts.lookups.load(Ordering::Relaxed));
    row.i64("shadowed", counts.shadowed.load(Ordering::Relaxed));
    row.i64("cors", counts.cors.load(Ordering::Relaxed));
    row.i64("cows", counts.cows.load(Ordering::Relaxed));
    row.i64("replaced", counts.replaced.load(Ordering::Relaxed));
    row.i64("pins", counts.pins.load(Ordering::Relaxed));
    row.u64("max_entries", counts.max_entries.get());
    row.u64("max_ids", counts.max_ids.get());
    row.u64("chunks", counts.chunks.get());
    row.i64("shadow_failures", counts.failures.load(Ordering::Relaxed));
    row.ctext("stage", STATE.stage.get());
    row.i64("entry_calls", watch.entry_calls.load(Ordering::Relaxed));
    row.i64("own", watch.own.load(Ordering::Relaxed));
    row.int("gthread", i32::from(!watch.gthread.get().is_null()));
    row.i64("foreign", watch.foreign.load(Ordering::Relaxed));
    row.i64("foreign_active", watch.foreign_active.load(Ordering::Relaxed));
    row.i64("census_full", watch.census_full.load(Ordering::Relaxed));
    row.u64("verifies", verify.verifies.get());
    row.u64("verified", verify.verified.get());
    row.u64("gone", verify.gone.get());
    row.u64("missed", verify.missed.get());
    row.hex_u64("missed_id", verify.missed_id.get());
    row.u64("verify_us", verify.verify_us.get());
    row.key("callers");
    if !row.fits() {
        return 0;
    }
    let mut shown: u32 = 0;
    for slot in &watch.census {
        let key = slot.key.load(Ordering::SeqCst);
        if key == 0 {
            continue;
        }
        let k = (key as u64).wrapping_sub(1);
        let before = row.mark();
        row.append_text(if shown != 0 { "," } else { "" });
        row.append_hex_u64(k >> 3);
        row.append_text(":");
        row.append_ctext(c_api::thread_name((k & 7) as u32));
        row.append_text(":");
        row.append_i64(slot.calls.load(Ordering::Relaxed));
        row.append_text(":");
        row.append_i64(slot.active.load(Ordering::Relaxed));
        // An entry goes in whole, with a byte to spare, or the list ends.
        if !row.keep_whole(before, 1) {
            break;
        }
        shown += 1;
    }
    if shown == 0 && row.has_room(1) {
        row.append_text("-");
    }
    row.length()
}
