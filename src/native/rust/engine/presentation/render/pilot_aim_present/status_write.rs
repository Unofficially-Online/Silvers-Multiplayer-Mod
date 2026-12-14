//! The pilot_aim_present_status row, written as C's status calls wrote it.
use x4::Row;

use super::c_api;
use super::sample_latch::own;
use super::state::STATE;

/// "armed= why= installed= own= frames= ... icons=<locks>/<icons> error= dofs= [moved= dot=...] [last=...]"
/// (paimp_status).
pub fn status(row: &mut Row) {
    row.int("armed", STATE.armed.raw());
    row.ctext("why", STATE.why.get());
    row.int("installed", STATE.installed.raw());
    row.uint("own", own());
    row.u64("frames", STATE.frames.get());
    row.u64("samples", STATE.samples.get());
    row.u64("guns", STATE.guns_seen.get());
    row.u64("shown", STATE.shown.get());
    row.u64("locks", STATE.locks.get());
    row.u64("points", STATE.points.get());
    row.u64("rest", STATE.rest.get());
    row.u64("stale", STATE.stale.get());
    row.u64("shape", STATE.shape.get());
    row.u64("unsolved", STATE.unsolved.get());
    row.u64("clamped", STATE.clamped.get());
    row.u64("values", STATE.values.get());
    row.key("icons").append_u64(STATE.icon_locks.get());
    row.append_text("/").append_u64(STATE.icons.get());
    row.fixed("error", f64::from(STATE.last_error.get()), 6);
    let dofs = STATE.dofs_seen.get().map(|b| b as u8);
    let end = dofs.iter().position(|&b| b == 0).unwrap_or(dofs.len());
    row.chars("dofs", &dofs[..end]);
    if row.fits() {
        row.u64("moved", STATE.refreshed.get());
        let dots = STATE.dots.get();
        row.key("dot").append_int(c_api::dot_installed());
        row.append_text("/").append_u64(dots);
        let mean = if dots != 0 { STATE.dot_sum.get() / dots as f64 } else { 0.0 };
        row.append_text("/").append_general(mean, 3);
        row.append_text("/").append_general(STATE.dot_max.get(), 3);
        row.append_text("/").append_u64(STATE.dots_refused.get());
    }
    // last=<tick>:<lock>:<shown>/<simulated>,... (radians)
    let last = STATE.last.get();
    if row.fits() {
        row.key("last").append_u64(last.tick);
        row.append_text(":").append_int(last.locked);
    }
    let mut k = 0;
    while row.fits() && k < last.count as usize {
        row.append_char(if k != 0 { b',' } else { b':' });
        row.append_fixed(f64::from(last.shown[k]), 4);
        row.append_text("/").append_fixed(f64::from(last.sim[k]), 4);
        k += 1;
    }
}
