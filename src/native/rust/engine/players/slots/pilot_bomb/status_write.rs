//! The PILOT_BOMB status row, written as C's snprintf calls wrote it.
use x4::{AtomicI64, Ordering, Row};

use super::c_api::{self, PLAYER_SLOTS};
use super::state::STATE;

/// A counter's value.
fn count(counter: &AtomicI64) -> i64 {
    counter.load(Ordering::SeqCst)
}

/// "raw=<d>:<c>:<d>:<c>/<d>:<c>:<d>:<c>": the last capture's raw picks of both players.
fn append_raw(row: &mut Row) {
    let distance = STATE.raw_distance.get();
    let component = STATE.raw_component.get();
    row.append_text(" raw=");
    for which in 0..2 {
        if which > 0 {
            row.append_text("/");
        }
        row.append_fixed(f64::from(distance[which][0]), 1).append_text(":");
        row.append_int(i32::from(component[which][0])).append_text(":");
        row.append_fixed(f64::from(distance[which][1]), 1).append_text(":");
        row.append_int(i32::from(component[which][1]));
    }
}

/// The head of the row, one snprintf in C.
fn head(row: &mut Row) {
    let c = &STATE.counts;
    row.append_text("installed=")
        .append_int(c_api::installed())
        .append_text(" why=")
        .append_ctext(c_api::why());
    row.append_text(" check=")
        .append_ctext(c_api::check_why())
        .append_text(" moves=")
        .append_i64(count(&c.moves));
    row.append_text(" elsewhere=").append_i64(count(&c.elsewhere)).append_text(" other=");
    row.append_i64(count(&c.other)).append_text(" idle=").append_i64(count(&c.idle)).append_text(" refused=");
    row.append_i64(count(&c.refused)).append_text(" leave_fails=").append_i64(count(&c.leave_fails));
    row.append_text(" classes=");
    for (i, class) in c.classes.iter().enumerate() {
        if i > 0 {
            row.append_text("/");
        }
        row.append_i64(count(class));
    }
    row.append_text(" capture=").append_i64(count(&c.captured)).append_text("/");
    row.append_i64(count(&c.capture_none)).append_text("/").append_i64(count(&c.capture_unportable));
    row.append_text("/").append_i64(c_api::pick_crowded()).append_text(" from=");
    row.append_i64(count(&c.capture_from[0])).append_text("/").append_i64(count(&c.capture_from[1]));
    row.append_text("/").append_i64(count(&c.capture_script));
    append_raw(row);
    row.append_text(" script=").append_int(STATE.script.get()).append_text(" pick_lost=");
    row.append_i64(count(&c.pick_lost)).append_text(" last=").append_u64(STATE.last_tick.get());
    row.append_text(":").append_uint(STATE.last_slot.get()).append_text(" slots=");
}

/// The row: the head, then per slot the Moves of its launchers, ticks with the trigger, with the secondary
/// trigger and with a pick, while the text fits (pbomb_status).
pub fn status(row: &mut Row) {
    head(row);
    let c = &STATE.counts;
    for k in 1..=PLAYER_SLOTS {
        if row.is_empty() || !row.fits() {
            break;
        }
        if k > 1 {
            row.append_text(",");
        }
        row.append_i64(count(&c.slots[k])).append_text("/").append_i64(count(&c.shots[k])).append_text("/");
        row.append_i64(count(&c.detonations[k])).append_text("/").append_i64(count(&c.picks[k]));
    }
}
