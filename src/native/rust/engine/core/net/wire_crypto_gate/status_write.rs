//! The wire crypto's status row (gate.wire_crypto_status): the counters, the stop, this player's public key and
//! the roster fingerprint in hex. The text is C's snprintf's, byte for byte.
use core::ffi::c_int;

use x4::Row;

use super::state::STATE;
use super::types::wipe_copy;

/// Writes the row (C's wcg_status): its length, or 0 when it does not fit or could not be made. The key is empty
/// before the HELLO, the roster before NGKEYS.
pub fn write_status(row: &mut Row<'_>, capacity: usize) -> c_int {
    let w = &STATE.wcg;
    let mut hs = w.hs.get();
    let rx = w.rx.get();
    row.append_text("armed=").append_int(w.armed.get());
    row.append_text(" established=").append_int(w.established.get());
    row.append_text(" keyed=").append_int(w.keyed.get());
    row.append_text(" establish_ms=").append_u64(w.establish_ms.get());
    row.append_text(" hellos=").append_u64(w.hellos.get());
    row.append_text(" keyreqs=").append_u64(w.keyreqs.get());
    row.append_text(" reports=").append_u64(w.reports.get());
    row.append_text(" sign_us=").append_u64(w.sign_us.get());
    row.append_text(" permits=").append_u64(w.permits.get());
    row.append_text(" cached=").append_u64(w.cached.get());
    row.append_text(" records=").append_u64(w.records.get());
    row.append_text(" verify_us=").append_u64(w.verify_us.get());
    row.append_text(" opened=").append_u64(rx.opened);
    row.append_text(" forged=").append_u64(rx.forged);
    row.append_text(" replayed=").append_u64(rx.replayed);
    row.append_text(" dropped=").append_u64(w.dropped.get());
    row.append_text(" sealed=").append_u64(w.tx.get().next);
    row.append_text(" stop=").append_uint(w.stop.get());
    row.append_text(" key=");
    if hs.state != 0 {
        append_hex(row, &hs.sign_pk);
    }
    row.append_text(" roster=");
    if w.keyed.get() != 0 {
        append_hex(row, &w.fingerprint.get());
    }
    wipe_copy(&mut hs);
    let n = row.length();
    if n > 0 && (n as usize) < capacity { n } else { 0 }
}

/// Appends `bytes` as two lowercase hex digits each (C's snprintf "%02x" per byte).
fn append_hex(row: &mut Row<'_>, bytes: &[u8]) {
    for &b in bytes {
        row.append_hex_digits(u32::from(b), 2);
    }
}
