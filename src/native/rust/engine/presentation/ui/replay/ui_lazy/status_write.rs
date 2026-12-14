//! The ui_lazy_status row (ul_status) and UI_LAZY_CALLERS (ul_callers_text). Tools parse both by their keys:
//! keep the text as it is. UI_LAZY_ROW stays the kept C ul_row (ui_lazy/c_kept_row.h).
use x4::{Ordering, Row, crt};

use super::c_api;
use super::state::STATE;
use super::types::{MODE_NAMES, Site, TARGET_BUILD, TARGET_LETTERS};

/// A counter's value as C reads the volatile word.
fn other(i: usize) -> i64 {
    STATE.other[i].load(Ordering::Relaxed)
}

/// The ui_lazy_status row; the length, 0 when it does not fit.
pub fn write_status(row: &mut Row) -> i32 {
    let mode = STATE.mode.get();
    let lua = STATE.lua.load();
    let sim = STATE.sim.load();
    let keyed = STATE.keyed.load();
    let build = TARGET_BUILD as usize;
    row.int("installed", STATE.installed.get());
    row.text("mode", MODE_NAMES[if (0..4).contains(&mode) { mode as usize } else { 0 }]);
    row.u64("frame", c_api::issued());
    row.key("lua").append_u64(lua[0]).append_text("/").append_u64(lua[1]).append_text("/").append_u64(lua[2]);
    row.key("sim").append_u64(sim[0]).append_text("/").append_u64(sim[1]).append_text("/").append_u64(sim[2]);
    row.key("other")
        .append_i64(other(0))
        .append_text("/")
        .append_i64(other(1))
        .append_text("/")
        .append_i64(other(2));
    row.u64("blocked", STATE.blocked.get());
    row.u64("unmapped", STATE.unmapped.get());
    row.i64("rows", c_api::rows());
    row.key("window").append_u64(STATE.window_from.get()).append_text("-").append_u64(STATE.window_to.get());
    row.int("restored", STATE.restored.get());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::Relaxed));
    row.key("keyed")
        .append_u64(keyed[0])
        .append_text("/")
        .append_u64(keyed[1])
        .append_text("/")
        .append_u64(keyed[2]);
    row.u64("unkeyed", STATE.unkeyed.get());
    row.key("build").append_u64(lua[build]).append_text("/").append_u64(sim[build]).append_text("/");
    row.append_i64(other(build));
    row.key("map").append_u64(STATE.map_blocked.get()).append_text("/").append_u64(STATE.map_passed.get());
    row.key("display").append_u64(STATE.display_blocked.get()).append_text("/");
    row.append_u64(STATE.display_passed.get());
    row.end()
}

/// ul_caller_order: by target, then the call's return address, then the one above it.
fn order(p: &Site, q: &Site) -> i32 {
    if p.target != q.target {
        return if p.target < q.target { -1 } else { 1 };
    }
    if p.c0 != q.c0 {
        return if p.c0 < q.c0 { -1 } else { 1 };
    }
    if p.c1 < q.c1 { -1 } else { i32::from(p.c1 > q.c1) }
}

/// UI_LAZY_CALLERS: one token per call site in a fixed order, 'c|t|u:caller/above=count'.
pub fn write_callers(row: &mut Row) -> i32 {
    STATE.sorted.with_mut(|sorted| {
        let mut n = 0usize;
        for e in &STATE.callers {
            if e.used.get() != 0 {
                sorted[n] =
                    Site { c0: e.c0.get(), c1: e.c1.get(), count: e.count.get(), target: e.target.get() };
                n += 1;
            }
        }
        crt::sort(&mut sorted[..n], order);
        row.uint("sites", n as u32);
        row.u64("full", STATE.callers_full.get());
        let mut i = 0;
        while i < n && row.fits() {
            let site = sorted[i];
            row.word("");
            let target = if site.target < 5 { site.target as usize } else { 0 };
            row.append_char(TARGET_LETTERS[target]).append_text(":").append_hex(site.c0).append_text("/");
            row.append_hex(site.c1).append_text("=").append_uint(site.count);
            i += 1;
        }
        row.end()
    })
}
