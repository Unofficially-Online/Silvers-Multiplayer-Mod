//! The UI_FRAMES status row; writing it also starts a new status window.
use x4::Row;

use super::c_api;
use super::state::STATE;
use super::types::{MODE_OBSERVE, MODE_ON};

/// The fields mode= .. map= (uif_status_mode).
fn status_mode(row: &mut Row) {
    let mode = STATE.mode.get();
    row.text(
        "mode",
        if mode == MODE_ON {
            "on"
        } else if mode == MODE_OBSERVE {
            "observe"
        } else {
            "off"
        },
    );
    row.ctext("stage", STATE.stage.get());
    row.ctext("why", STATE.why.get());
    row.u64("frames", STATE.frames.get());
    row.u64("passes", STATE.passes.get());
    row.key("skips");
    row.append_text("menu:");
    row.append_u64(STATE.skip_menu.get());
    row.append_text("/join:");
    row.append_u64(STATE.skip_join.get());
    row.append_text("/ui:");
    row.append_u64(STATE.skip_ui.get());
    row.append_text("/state:");
    row.append_u64(STATE.skip_state.get());
    row.append_text("/budget:");
    row.append_u64(STATE.skip_budget.get());
    let calls = STATE.ui_calls.get();
    row.u64("ui_calls", calls);
    row.u64("ui_mean_us", if calls != 0 { STATE.ui_us_sum.get() / calls } else { 0 });
    row.u64("ui_max_us", STATE.ui_us_max.get());
    row.u64("ui_est_us", STATE.ui_est_us.get());
    row.u64("ui_mid", STATE.mid_ui.get());
    row.u64("ui_render", STATE.render_ui.get());
    row.u64("maps", STATE.maps.get());
    row.u64("map_skips", STATE.map_skips.get());
    row.u64("refills", STATE.refills.get());
    row.u64("map_faults", STATE.map_faults.get());
    row.int("map_off", STATE.map_off.get());
    let passes = STATE.passes.get();
    row.u64("map_mean_us", if passes != 0 { STATE.map_us_sum.get() / passes } else { 0 });
    row.u64("rng_steps", STATE.rng_steps.get());
    row.u64("rng_unknown", STATE.rng_unknown.get());
    row.u64("menu_steps", STATE.menu_steps.get());
    row.u64("nested", STATE.nested.get());
    row.i64("s_last_x1000", x4::float::to_i64_c(STATE.s_last.get() * 1000.0));
    row.key("map");
    row.append_u64(STATE.map_frames.at(0));
    row.append_text("/");
    row.append_u64(STATE.map_frames.at(1));
    row.append_text("/");
    row.append_u64(STATE.map_frames.at(2));
}

/// The UI_FRAMES row, then a new status window (uif_status).
pub fn status(row: &mut Row) {
    let now = c_api::qpc();
    let start = STATE.win_start.get();
    let span = if start != 0 && now > start { now - start } else { 0 };
    let span_us = c_api::us_of(span);
    let map_fps_x10 = if span_us != 0 { STATE.win_moved.get().wrapping_mul(10_000_000) / span_us } else { 0 };
    let ui_fps_x10 = if span_us != 0 { STATE.win_ui.get().wrapping_mul(10_000_000) / span_us } else { 0 };
    let frames = STATE.win_frames.get();
    let win_age = if frames != 0 { STATE.win_age_sum_us.get() / frames } else { 0 };
    status_mode(row);
    row.key("moved");
    row.append_u64(STATE.map_moved.at(0));
    row.append_text("/");
    row.append_u64(STATE.map_moved.at(1));
    row.append_text("/");
    row.append_u64(STATE.map_moved.at(2));
    row.key("age_us");
    for kind in 0..3 {
        if kind != 0 {
            row.append_text("/");
        }
        let kind_frames = STATE.map_frames.at(kind);
        row.append_u64(if kind_frames != 0 { STATE.age_sum_us.at(kind) / kind_frames } else { 0 });
    }
    row.key("age_max_us");
    row.append_u64(STATE.age_max_us.at(0));
    row.append_text("/");
    row.append_u64(STATE.age_max_us.at(1));
    row.append_text("/");
    row.append_u64(STATE.age_max_us.at(2));
    row.u64("win_ms", span_us / 1000);
    row.u64("win_frames", STATE.win_frames.get());
    row.u64("win_moved", STATE.win_moved.get());
    row.u64("win_ui", STATE.win_ui.get());
    row.u64("win_age_us", win_age);
    row.u64("map_fps_x10", map_fps_x10);
    row.u64("ui_fps_x10", ui_fps_x10);
    STATE.win_age_sum_us.set(0);
    STATE.win_ui.set(0);
    STATE.win_moved.set(0);
    STATE.win_frames.set(0);
    STATE.win_start.set(now);
}
