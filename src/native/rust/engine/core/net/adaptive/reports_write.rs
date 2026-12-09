//! While waiting: the reports whose permits have not come are sent again (lookahead.h keeps and sends them). With
//! forwarding from F-k on (the permit of F+1 waits for that report), up to the whole window back; without it the
//! window's kmax.
use super::c_api::{report_holds, report_send, report_sent_ms};
use super::copies_resolve::window;
use super::hellos_write::send_hellos;
use super::schedule_resolve::entry;
use super::state::STATE;
use super::types::{RESEND_MS, RING};

/// The window k of the newest change: the longer lag of the last two entries, less one (0 before the plan).
fn newest_k() -> u64 {
    let epoch = STATE.epoch.get();
    if epoch == 0 {
        return 0;
    }
    let last = entry(epoch - 1).lag;
    let lag = if epoch > 1 && entry(epoch - 2).lag > last { entry(epoch - 2).lag } else { last };
    u64::from(lag.wrapping_sub(1))
}

/// Sends again every report of the span not sent for RESEND_MS (C's adapt_resend); report 0 takes the hellos along.
pub fn resend_overdue(completed: u64, now_ms: u64) {
    let span = u64::from(if window() != 0 { STATE.forward_top.get() } else { STATE.kmax.get() });
    let k = newest_k();
    let mut tick = completed.saturating_sub(span);
    let last = STATE.final_tick.get();
    if window() != 0 && last > k && tick < last - k {
        tick = last - k;
    }
    while tick <= completed {
        let slot = (tick % RING as u64) as usize;
        if report_holds(slot, tick) && now_ms.wrapping_sub(report_sent_ms(slot)) >= RESEND_MS {
            report_send(slot, now_ms);
            STATE.resends.bump();
            if tick == 0 {
                send_hellos();
            }
        }
        tick = tick.wrapping_add(1);
    }
}
