//! The row ring: kind 0, a swapped effect call that took runtime IDs; kind 1, every effect call of the trace
//! window.
use x4::{Ordering, gate};

use super::state::STATE;
use super::types::{ROWS, RowValues};

/// Write `values` at the next ring index (C's prng_row_add; the fields in C's order).
pub fn row_write(values: &RowValues) {
    let at = STATE.rows.fetch_add(1, Ordering::SeqCst);
    let row = &STATE.rows_ring[(at as u64 % ROWS as u64) as usize];
    row.tick.set(values.tick);
    row.owner.set(values.owner);
    row.first_shared.set(values.first_shared);
    row.site.set(values.site);
    row.ordinal.set(values.ordinal);
    row.shared.set(values.shared);
    row.local.set(values.local);
    row.kind.set(values.kind);
    row.scope.set(values.scope);
    row.swapped.set(values.swapped);
    row.found.set(values.found);
    row.draws.set(values.draws);
}

/// The tick is inside the trace window (C's prng_traced).
pub fn traced_verify() -> bool {
    let tick = gate::tick();
    tick >= STATE.trace_first.get() && tick <= STATE.trace_last.get()
}
