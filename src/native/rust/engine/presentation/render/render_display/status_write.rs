//! The display's session counters and its bounded per-frame trace.
use x4::{Row, math};

use super::types::{BUCKETS, ROWS, Stat};
use super::{c_api as c, control_arm};

/// Report zero until at least one sample contributed to the sum.
pub fn mean(stat: &Stat) -> f64 {
    if stat.n.get() == 0 { 0.0 } else { stat.sum.get() / stat.n.get() as f64 }
}

/// The three times in each field are the last, integer average and maximum.
fn times(row: &mut Row<'_>, last: u64, total: u64, count: u64, peak: u64) {
    row.append_u64(last);
    row.append_text("/");
    row.append_u64(total.checked_div(count).unwrap_or(0));
    row.append_text("/");
    row.append_u64(peak);
}

/// The first fields describe the armed modes and the sampling and drawing passes.
fn camera(row: &mut Row<'_>) {
    row.ctext("camera", control_arm::name(c::camera_mode.get()));
    row.ctext("motion", control_arm::name(c::motion_mode.get()));
    row.int("armed", c::armed.get());
    row.int("active", c::active_value());
    row.ctext("stage", c::stage());
    row.ctext("why", c::why());
    row.u64("tick", c::last_tick.get());
    row.fixed("s_last", c::s_last.get(), 3);
    row.fixed("s_max", c::s_max.get(), 3);
    row.u64("samples", c::samples.get());
    row.u64("sample_fail", c::sample_fail.get());
    row.key("sample_us");
    times(row, c::sample_us.get(), c::sample_us_sum.get(), c::samples.get(), c::sample_us_max.get());
    row.u64("frames", c::frames.get());
    row.u64("step_frames", c::step_frames.get());
    row.u64("render_frames", c::render_frames.get());
    row.key("apply_us");
    times(row, c::apply_us.get(), c::apply_us_sum.get(), c::frames.get(), c::apply_us_max.get());
    row.flag("zone", !c::zone_ptr.get().is_null());
    row.uint("items", c::count_at(c::generation.get()));
    row.u64("items_max", c::items_max.get());
    row.u64("capped", c::capped.get());
    row.u64("zone_missing", c::zone_missing.get());
    row.u64("moved", c::moved_last.get());
    row.u64("swapped", c::swapped_total.get());
    row.u64("restores", c::restores.get());
    row.u64("owned", c::owned.get());
    row.u64("overrides", c::overridden.get());
    row.u64("override_refused", c::override_refused.get());
    row.u64("stale", c::stale_total.get());
    row.u64("snaps", c::snaps.get());
    row.u64("reparented", c::reparented.get());
}

/// Each error pair reports the mean followed by the maximum.
fn error(row: &mut Row<'_>, stat: &Stat) {
    row.append_general(mean(stat), 4);
    row.append_text("/");
    row.append_general(stat.max.get(), 4);
}

/// The eight position buckets precede the camera's movement counters.
fn displacements(row: &mut Row<'_>) {
    row.general("disp_m", c::disp_m.get(), 4);
    row.general("disp_rad", c::disp_rad.get(), 4);
    row.key("err_m");
    error(row, c::metres(false));
    row.key("err_rad");
    error(row, c::radians(false));
    row.u64("err_n", c::metres(false).n.get());
    row.key("err_hist");
    for i in 0..BUCKETS {
        if i != 0 {
            row.append_text(",");
        }
        row.append_u64(c::metres(false).bucket.at(i));
    }
    row.u64("cam_written", c::cam_written_n.get());
    row.u64("cam_restored", c::cam_restored.get());
    row.u64("eye_restored", c::eye_restored.get());
    row.u64("cam_identity", c::cam_identity.get());
    row.u64("cam_stale", c::cam_stale.get());
    row.u64("cam_snaps", c::cam_snaps.get());
    row.u64("cam_resets", c::cam_resets.get());
    row.u64("cam_cached", c::cam_cached.get());
    row.u64("chain", c::chain.get());
    row.u64("chain_parent", c::chain_parent.get());
    row.general("cam_rad", c::cam_rad_max.get(), 4);
    row.general("cam_m", c::cam_m_max.get(), 4);
}

/// Keep the other cameras in the probe's slash-separated order.
fn others(row: &mut Row<'_>) {
    row.key("others");
    row.append_u64(c::oth_cameras.get());
    for count in [
        &c::oth_written,
        &c::oth_restored,
        &c::oth_eye,
        &c::oth_foreign,
        &c::oth_table,
        &c::oth_parent,
        &c::oth_full,
    ] {
        row.append_text("/");
        row.append_u64(count.get());
    }
}

/// Root mean square and worst judder in thousandths of a step.
fn timing(row: &mut Row<'_>) {
    row.ctext("clock", c::clock_name(c::clock_mode.get()));
    row.u64("clock_resets", c::clock_resets.get());
    row.key("judder_x1000");
    let rms = if c::judder_n.get() != 0 {
        1000.0 * math::sqrt(c::judder_sum2.get() / c::judder_n.get() as f64)
    } else {
        0.0
    };
    row.append_fixed(rms, 0);
    row.append_text("/");
    row.append_fixed(1000.0 * c::judder_max.get(), 0);
    row.u64("judder_n", c::judder_n.get());
    row.u64("stalls", c::judder_stalls.get());
    row.u64("skips", c::judder_skips.get());
    row.key("walk");
    row.append_int(c::walk_on.get());
    for count in [&c::walk_steps, &c::walk_frames, &c::walk_resets, &c::walk_snaps] {
        row.append_text("/");
        row.append_u64(count.get());
    }
    row.append_text("/");
    row.append_general(c::walk_m_max.get(), 3);
    row.u64("chain_carried", c::chain_carried.get());
}

/// Build the complete RENDER_DISPLAY row in the caller's buffer.
pub fn status(row: &mut Row<'_>) {
    camera(row);
    displacements(row);
    row.key("cam_err_m");
    error(row, c::metres(true));
    row.key("cam_err_rad");
    error(row, c::radians(true));
    row.u64("cam_err_n", c::metres(true).n.get());
    row.u64("foreign", c::foreign.get());
    row.u64("nested", c::nested.get());
    row.i64("failures", c::failures());
    row.int("restored", c::restored.get());
    others(row);
    timing(row);
}

/// Skip overwritten rows but leave a cursor at or beyond the end untouched.
pub fn retained(seq: u64) -> Option<u64> {
    if seq >= c::row_seq.get() {
        return None;
    }
    if c::row_seq.get().wrapping_sub(seq) > ROWS {
        Some(c::row_seq.get().wrapping_sub(ROWS))
    } else {
        Some(seq)
    }
}

/// Report a rendered frame, converting radians and metres to milliradians and millimetres.
pub fn detail(row: &mut Row<'_>, seq: u64) {
    let record = c::trace((seq % ROWS) as u32);
    row.u64("seq", record.seq.get());
    row.u64("tick", record.tick.get());
    row.text("kind", if record.kind.get() != 0 { "render" } else { "step" });
    row.u64("wall_ms", record.wall_ms.get());
    row.fixed("s", record.s.get(), 4);
    row.fixed("cam_mrad", record.cam_rad.get() * 1000.0, 3);
    row.fixed("cam_mm", record.cam_m.get() * 1000.0, 1);
    row.uint("moved", record.moved.get());
    row.uint("swapped", record.swapped.get());
    row.uint("stale", record.stale.get());
    row.uint("table", record.table.get());
    row.fixed("disp_mm", record.disp_m.get() * 1000.0, 1);
}
