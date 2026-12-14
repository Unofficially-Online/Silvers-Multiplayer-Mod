//! The GUIDANCE_LOCAL status row.
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::MODULE_PREFIX;

/// The status row into `row` (C's glocal_status).
pub fn status_write(row: &mut Row<'_>) {
    row.int("armed", STATE.armed.get());
    row.int("on", STATE.on.load(Ordering::SeqCst));
    row.ctext("stage", STATE.stage.get());
    row.i64("md", STATE.md.load(Ordering::Relaxed));
    row.i64("route", STATE.route.load(Ordering::Relaxed));
    row.i64("unnamed", STATE.unnamed.load(Ordering::Relaxed));
    row.key("module");
    // At most the module text's length less one: C's "%.*s" of sizeof(glocal_module) - 2 bytes.
    row.append_chars(&MODULE_PREFIX[..MODULE_PREFIX.len() - 1]);
}
