//! The TURRET_ASSIST status fields (tast_status): installed, the counters, why, check, the answers per slot.
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::SLOTS;

/// C's `n + snprintf(out + n, capacity - n, ...)` at byte n (callers keep 0 <= n < capacity).
fn text_write(out: &mut [u8], n: i32, part: impl FnOnce(&mut Row<'_>)) -> i32 {
    let at = usize::try_from(n).expect("turret assist text: a negative position");
    let mut row = Row::begin(&mut out[at..]);
    part(&mut row);
    n + row.length()
}

/// The fields into `out`; 0 when they do not fit (tast_status).
pub fn status(out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let fits = |n: i32| n > 0 && (n as usize) < capacity;
    let mut n = text_write(out, 0, |row| {
        row.append_text("installed=")
            .append_int(STATE.installed.get())
            .append_text(" calls=")
            .append_i64(STATE.calls.load(Ordering::SeqCst))
            .append_text(" changed=")
            .append_i64(STATE.changed.load(Ordering::SeqCst))
            .append_text(" none=")
            .append_i64(STATE.none.load(Ordering::SeqCst))
            .append_text(" why=")
            .append_ctext(STATE.why.get())
            .append_text(" check=")
            .append_ctext(STATE.check_why.get())
            .append_text(" slots=");
    });
    let mut k = 2;
    while fits(n) && k <= SLOTS {
        let answered = STATE.answered[k].load(Ordering::SeqCst);
        n = text_write(out, n, |row| {
            row.append_text(if k > 2 { "/" } else { "" }).append_i64(answered);
        });
        k += 1;
    }
    if fits(n) { n } else { 0 }
}
