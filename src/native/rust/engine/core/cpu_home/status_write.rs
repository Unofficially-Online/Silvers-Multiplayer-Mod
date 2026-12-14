//! The status row (C: chome_status, one snprintf).
use x4::{Ordering, Row};

use super::state::STATE;

/// armed, stage, role, the two caches' MiB, the home mask, cores, base, own, core, live X4, busy, moves.
pub fn status(row: &mut Row<'_>) {
    let home = STATE.home.get();
    row.append_text("armed=").append_int(STATE.armed.get());
    row.append_text(" stage=").append_ctext(STATE.stage.get());
    row.append_text(" role=").append_int(STATE.role_now.get());
    row.append_text(" l3_mb=").append_uint(home.bytes >> 20);
    row.append_text("/").append_uint(STATE.next_bytes.get() >> 20);
    row.append_text(" home=").append_hex_u64(home.mask);
    row.append_text(" cores=").append_uint(STATE.core_count.get());
    row.append_text("/").append_uint(STATE.fast_cores.get());
    row.append_text(" base=").append_hex_u64(STATE.base_now.get());
    row.append_text(" own=").append_int(STATE.own.get());
    row.append_text(" core=").append_hex_u64(STATE.core_now.get());
    row.append_text(" x4=").append_uint(STATE.x4s.get());
    row.append_text(" busy=").append_int(STATE.busy.get());
    row.append_text(" moves=").append_int(STATE.moves.load(Ordering::Relaxed));
    row.append_text("/").append_int(STATE.core_moves.load(Ordering::Relaxed));
}
