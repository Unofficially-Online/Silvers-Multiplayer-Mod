//! The attack part of pilot_fire's status row, written as C's snprintf calls wrote it.
use x4::{AtomicI64, Ordering, Row};

use super::c_api::PLAYER_SLOTS;
use super::state::STATE;

/// A counter's value.
fn count(counter: &AtomicI64) -> i64 {
    counter.load(Ordering::SeqCst)
}

/// `counters[first..]` as "<a>/<b>/...", one appender per value while the text fits.
fn append_slots(row: &mut Row, counters: &[AtomicI64], first: usize) {
    for (k, counter) in counters.iter().enumerate().take(PLAYER_SLOTS + 1).skip(first) {
        if row.is_empty() || !row.fits() {
            break;
        }
        if k > first {
            row.append_text("/");
        }
        row.append_i64(count(counter));
    }
}

/// "attacks=<stage> own= group= told= unscoped= owner= slots=", then boosts, stray, owner calls, company,
/// relations and claims, each part only while the text fits (patk_status).
pub fn status(row: &mut Row) {
    let c = &STATE.counts;
    row.append_text("attacks=")
        .append_ctext(STATE.stage.get())
        .append_text(" own=")
        .append_i64(count(&c.own));
    row.append_text(" group=").append_i64(count(&c.group)).append_text(" told=").append_i64(count(&c.told));
    row.append_text(" unscoped=").append_i64(count(&c.unscoped)).append_text(" owner=");
    row.append_i64(count(&c.owner_posts)).append_text(" slots=");
    append_slots(row, &c.slot, 1);
    if !row.is_empty() && row.fits() {
        row.append_text(" boosts=").append_i64(count(&c.boost[0]));
    }
    for k in 1..=PLAYER_SLOTS {
        if row.is_empty() || !row.fits() {
            break;
        }
        row.append_text("/").append_i64(count(&c.boost[k]));
    }
    if !row.is_empty() && row.fits() {
        row.append_text(" stray=").append_i64(count(&c.stray)).append_text(" owner_calls=");
        row.append_i64(count(&c.owner_calls))
            .append_text(" owner_last=")
            .append_hex64(count(&c.owner_last) as u64);
        row.append_text(" fleet=").append_i64(count(&c.fleet_posts)).append_text(" faction=");
        row.append_i64(count(&c.faction)).append_text(" company=");
    }
    append_slots(row, &c.company, 2);
    if !row.is_empty() && row.fits() {
        row.append_text(" relations1=").append_i64(count(&c.relations[1])).append_text(" relations=");
    }
    append_slots(row, &c.relations, 2);
    if !row.is_empty() && row.fits() {
        row.append_text(" claims=");
    }
    append_slots(row, &c.claims, 2);
}
