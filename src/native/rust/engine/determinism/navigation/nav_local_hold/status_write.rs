//! The NAV_LOCAL_HOLD status row (C's nlh_status).
use x4::{Ordering, Row};

use super::state::STATE;

/// on stage installed held ticks first=<tick>:<owner> last=<tick>:<owner> ui dispatch present render view
/// pairs, then the preview hold's preview_step blocked at, in C's order.
pub fn status_write(row: &mut Row<'_>) {
    let hold = &STATE.hold;
    row.int("on", hold.on.load(Ordering::Relaxed));
    row.ctext("stage", hold.stage.get());
    row.int("installed", STATE.hook.installed.raw());
    row.u64("held", hold.held.get());
    row.u64("ticks", hold.ticks.get());
    row.key("first");
    row.append_u64(hold.first_tick.get());
    row.append_text(":");
    row.append_hex_u64(hold.first_owner.get());
    row.key("last");
    row.append_u64(hold.tick_last.get());
    row.append_text(":");
    row.append_hex_u64(hold.last_owner.get());
    row.u64("ui", hold.scopes.at(0));
    row.u64("dispatch", hold.scopes.at(1));
    row.u64("present", hold.scopes.at(2));
    row.u64("render", hold.scopes.at(3));
    row.u64("view", hold.scopes.at(4));
    row.uint("pairs", hold.pairs.get());
    let step = &STATE.step;
    row.int("preview_step", step.installed.raw());
    row.u64("blocked", step.held.get());
    row.u64("at", step.tick.get());
}
