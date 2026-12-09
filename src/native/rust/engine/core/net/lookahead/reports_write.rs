//! The window's reports: sealed into the ring, sent to the relay once, copied along with the next one, and sent
//! again while the client waits. The ring holds k+1 consecutive ticks, so their slots never collide.
use core::ffi::c_char;

use super::c_api::{blob_valid, count_wait, peer_resend_from, send_report_packet, window_k};
use super::state::STATE;
use super::types::{PACKET_BYTES, RESEND_MS, RING};

/// The ring slot of a tick.
pub fn slot_of(tick: u64) -> usize {
    (tick % RING as u64) as usize
}

/// When the slot holds the report of `tick`: its last send time (0: not sent yet).
pub fn report_sent_ms(slot: usize, tick: u64) -> Option<u64> {
    STATE.reports.with_mut(|reports| {
        let report = &reports[slot];
        (report.used != 0 && report.tick == tick).then_some(report.sent_ms)
    })
}

/// Keeps the report of `tick` (C's lookahead_seal): the datagram (None = NULL; empty = a length C refuses) and the
/// sealed proposal (None = NULL, which wire's blob check refuses). False when either is refused; nothing changes then.
pub fn seal(tick: u64, packet: Option<&[u8]>, blob: Option<&[u8]>) -> bool {
    let Some(packet) = packet else {
        return false;
    };
    if packet.is_empty() || packet.len() >= PACKET_BYTES || !blob_valid(blob) {
        return false;
    }
    let Some(blob) = blob else {
        return false; // unreachable: wire's check refuses NULL
    };
    STATE.reports.with_mut(|reports| {
        let report = &mut reports[slot_of(tick)];
        report.tick = tick;
        report.used = 1;
        report.sent_ms = 0;
        report.length = packet.len();
        copy_text(&mut report.packet, packet);
        copy_text(&mut report.blob, blob);
    });
    true
}

/// Copies `text` and its 0 into the start of `to` (C's memcpy of length + 1 bytes); the rest of `to` is left.
fn copy_text(to: &mut [c_char], text: &[u8]) {
    for (byte, &from) in to.iter_mut().zip(text) {
        *byte = from as c_char;
    }
    to[text.len()] = 0;
}

/// Sends the report in `slot` and stamps it (C's lookahead_send): the gate counts every send as a wait.
pub fn send(slot: usize, now_ms: u64) {
    send_report_packet(slot);
    STATE.reports.with_mut(|reports| reports[slot].sent_ms = now_ms);
    count_wait();
}

/// Sends the new report of `tick` and copies of the reports before it (C's lookahead_send_new); the copies leave
/// the resend timer alone, the relay keeps the first copy and checks the others equal.
pub fn send_new(tick: u64, now_ms: u64) {
    send(slot_of(tick), now_ms);
    let mut i: u32 = 1;
    while i <= STATE.redundant.get() && (i as usize) < RING && u64::from(i) <= tick {
        let older = tick - u64::from(i);
        let slot = slot_of(older);
        if report_sent_ms(slot, older).is_some() {
            send_report_packet(slot);
            STATE.copies.bump();
        }
        i += 1;
    }
}

/// While waiting, sends again every report of the window not sent for RESEND_MS (C's lookahead_resend); the report
/// of tick completed-k is the one the awaited permit needs.
pub fn resend_overdue(completed: u64, now_ms: u64) {
    let k = u64::from(window_k());
    let mut tick = peer_resend_from(completed.saturating_sub(k));
    while tick <= completed {
        let slot = slot_of(tick);
        if let Some(sent_ms) = report_sent_ms(slot, tick)
            && now_ms.wrapping_sub(sent_ms) >= RESEND_MS
        {
            send(slot, now_ms);
            STATE.resends.bump();
        }
        tick = tick.wrapping_add(1);
    }
}
