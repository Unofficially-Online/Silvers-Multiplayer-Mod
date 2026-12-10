//! The DISPLAY_CLOCK row, written as C's status calls wrote it (C's dclk_status).
use x4::Row;

use super::state::STATE;
use super::types::{SITE_EFFECT, SITE_GLOW};

/// "mode= frames=<n>/<moved>/<still>/<back>/<clamped> dt= s= effect=<calls>/<given> glow=.. main=.. sites=".
pub fn status(row: &mut Row<'_>) {
    let frame = &STATE.frame;
    let main = &STATE.main;
    row.text("mode", if STATE.mode.get() != 0 { "on" } else { "off" });
    row.key("frames").append_u64(frame.frames.get()).append_text("/").append_u64(frame.moved.get());
    row.append_text("/").append_u64(frame.still.get()).append_text("/").append_u64(frame.back.get());
    row.append_text("/").append_u64(frame.clamped.get());
    row.fixed("dt", frame.dt.get(), 6);
    row.fixed("s", frame.s.get(), 4);
    let (effect, glow) = (SITE_EFFECT as usize, SITE_GLOW as usize);
    row.key("effect").append_u64(STATE.calls.at(effect)).append_text("/").append_u64(STATE.given.at(effect));
    row.key("glow").append_u64(STATE.calls.at(glow)).append_text("/").append_u64(STATE.given.at(glow));
    row.key("main").append_u64(main.draws.get()).append_text("/").append_u64(main.given.get());
    row.append_text("/").append_u64(main.x4_zero.get()).append_text("/").append_u64(main.our_zero.get());
    row.append_text("/").append_u64(main.restored.get());
    row.int("sites", STATE.patches.sites_installed.get());
}
