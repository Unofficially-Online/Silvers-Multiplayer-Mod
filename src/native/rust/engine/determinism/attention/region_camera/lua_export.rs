//! Lua entry points for camera options, admitted frames, diagnostic cursors and status.
use x4::lua::Lua;
use x4::{Row, float, math};

use super::c_api;
use super::effect_rows_log;
use super::frame::{cameras_update, groups_arm};
use super::highway::{highway_rows_log, pick_rows_show};
use super::state::STATE;
use super::status;
use super::types::{STANDINS, group, row_group};

/// First integer outside the gate's Lua cursor range.
const LIMIT: f64 = 9_007_199_254_740_992.0;
/// Field scan and quiet cells compare the result without skipping.
pub const CHECK: i32 = 1;
/// Field scan and quiet cells skip unchanged work.
pub const SKIP: i32 = 2;
/// Observe the traffic pass.
pub const OBSERVE: i32 = 1;
/// Supply the traffic pass with the latched view.
pub const VIEW: i32 = 2;

/// Only an existing group can accept a variant rearm.
fn armed(g: u32) -> bool {
    c_api::armed_groups() & (1 << g) != 0
}

/// Quiet cells and field scan own their mode flags and must agree on a reload.
fn scan(g: u32, wanted: i32) -> bool {
    if armed(g) {
        let mode = if g == group::QUIET_CELLS { c_api::quiet_mode() } else { c_api::scan_mode() };
        if mode != wanted {
            return false;
        }
    }
    if !groups_arm::arm(g as i32) {
        return false;
    }
    if g == group::QUIET_CELLS {
        c_api::set_quiet_mode(wanted);
    } else {
        c_api::set_scan_mode(wanted);
    }
    true
}

/// View mode needs the rendering side first. Publish the selected mode after a successful arm.
fn traffic_pass(wanted: i32) -> bool {
    if (wanted == VIEW && !armed(group::TRAFFIC_VIEWS))
        || (c_api::pass_mode() != 0 && c_api::pass_mode() != wanted)
        || !groups_arm::arm(group::TRAFFIC_PASS as i32)
    {
        return false;
    }
    c_api::set_hook_only(u32::from(wanted == VIEW));
    c_api::set_pass_mode(wanted);
    true
}

/// The region mode remains set if the follow-up generation group cannot arm.
fn region(sim: bool) -> bool {
    if (armed(group::REGION) && STATE.rsim.get() != i32::from(sim)) || !groups_arm::arm(group::REGION as i32)
    {
        return false;
    }
    STATE.rsim.set(i32::from(sim));
    !sim || groups_arm::arm(group::REGION_SIM as i32)
}

/// A block and a single view may replace each other. Multiple views are a distinct latch.
fn fill(mode: &[u8]) -> bool {
    let views = mode == b"field_fill_views";
    if (armed(group::FIELD_FILL) && STATE.fill_views.get() != i32::from(views))
        || !groups_arm::arm(group::FIELD_FILL as i32)
    {
        return false;
    }
    STATE.fill_view.set(i32::from(mode == b"field_fill" || views));
    STATE.fill_views.set(i32::from(views));
    true
}

/// Match the full Lua string, including any embedded NUL, before acting on a group.
fn arm(mode: &[u8]) -> bool {
    let group = match mode {
        b"field_stores_reader" => {
            let stores = armed(group::FIELD_STORES);
            if stores {
                STATE.fs_reader.set(1);
            }
            return stores;
        }
        b"quiet_cells" => return scan(group::QUIET_CELLS, SKIP),
        b"quiet_cells_check" => return scan(group::QUIET_CELLS, CHECK),
        b"field_scan" => return scan(group::FIELD_SCAN, SKIP),
        b"field_scan_check" => return scan(group::FIELD_SCAN, CHECK),
        b"view" => return region(false),
        b"sim" => return region(true),
        b"fields" => group::FIELDS,
        b"traffic" => group::TRAFFIC,
        b"effects" => group::EFFECTS,
        b"effect_rows" => group::EFFECT_ROWS,
        b"highway" => group::HIGHWAY,
        b"scenes" => group::SCENES,
        b"context" => group::CONTEXT,
        b"policy" => group::POLICY,
        b"shape_refresh" => group::SHAPE_REFRESH,
        b"mining" => row_group::MINING,
        b"xs_detail" => row_group::XS,
        b"camera_probe" => row_group::PROBE,
        b"highway_rows" => row_group::HIGHWAY_ROWS,
        b"highway_speed" => group::HIGHWAY_SPEED,
        b"sound_rng" => group::SOUND,
        b"view_scenes" => group::VIEW_SCENES,
        b"field_fill" | b"field_fill_block" | b"field_fill_views" => return fill(mode),
        b"field_stores" => group::FIELD_STORES,
        b"effect_views" => group::EFFECT_VIEWS,
        b"traffic_views" => group::TRAFFIC_VIEWS,
        b"traffic_rows" => group::TRAFFIC_ROWS,
        b"traffic_pass_observe" => return traffic_pass(OBSERVE),
        b"traffic_pass_view" => return traffic_pass(VIEW),
        _ => return false,
    };
    groups_arm::arm(group as i32)
}

/// Arm one group or a variant of it before the first admitted frame.
pub fn region_camera(lua: &mut Lua) -> i32 {
    let ok = lua.text(1).is_some_and(arm);
    lua.push_flag(ok);
    1
}

/// Accept a whole number in the inclusive range for a bounded option.
fn bounded(n: f64, low: f64, high: f64) -> bool {
    n.is_finite() && n >= low && n <= high && math::floor(n) == n
}

/// Accept a nonnegative cursor or positive frame tick below the Lua whole-number limit.
fn cursor(n: f64, low: f64) -> bool {
    n.is_finite() && n >= low && n < LIMIT && math::floor(n) == n
}

/// Set the stand-in count for the policy.
pub fn standins(lua: &mut Lua) -> i32 {
    let n = lua.number(1);
    lua.push_flag(bounded(n, 2.0, STANDINS as f64) && groups_arm::standins(float::to_u32_c(n)));
    1
}

/// Return the last coverage count only on an accepted UI call.
pub fn uncovered(lua: &mut Lua) -> i32 {
    let count = if c_api::accept_ui() != 0 { c_api::uncovered() } else { 0 };
    lua.push_number(f64::from(count));
    1
}

/// Run the camera update after the gate has latched its viewpoints.
pub fn frame(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    lua.push_flag(cursor(tick, 1.0) && cameras_update::frame(float::to_u64_c(tick)) != 0);
    1
}

/// Read the index before the optional UI guard. Missing rows are nil, including invalid indices.
fn row<const N: usize>(lua: &mut Lua, ui: bool, write: fn(u64, &mut Row<'_>) -> i32) -> i32 {
    let index = lua.number(1);
    let mut out = [0; N];
    if (!ui || c_api::accept_ui() != 0) && cursor(index, 0.0) {
        let n = write(float::to_u64_c(index), &mut Row::begin(&mut out));
        if n != 0 {
            lua.push_text(&out[..n as usize]);
            return 1;
        }
    }
    lua.push_nil();
    1
}

/// Read a single effect row on the UI thread.
pub fn effect_row(lua: &mut Lua) -> i32 {
    row::<256>(lua, true, effect_rows_log::effect_row)
}

/// Arm policy rows, preserving zero as the first-tick sentinel.
pub fn policy_rows(lua: &mut Lua) -> i32 {
    let ticks = lua.number(1);
    let from = lua.number(2);
    lua.push_flag(
        bounded(ticks, 1.0, 600.0)
            && cursor(from, 0.0)
            && pick_rows_show::pick_rows_arm(float::to_u32_c(ticks), float::to_u64_c(from)),
    );
    1
}

/// Read one viewpoint policy decision.
pub fn policy_row(lua: &mut Lua) -> i32 {
    row::<192>(lua, false, pick_rows_show::pick_row)
}

/// A missing or zero start selects highway rows starting at tick one.
pub fn highway_rows(lua: &mut Lua) -> i32 {
    let ticks = lua.number(1);
    let from = lua.number(2);
    let from = if from == 0.0 { 1.0 } else { from };
    lua.push_flag(
        ticks.is_finite()
            && from.is_finite()
            && (1.0..=3600.0).contains(&ticks)
            && math::floor(ticks) == ticks
            && (1.0..=1_000_000.0).contains(&from)
            && math::floor(from) == from
            && highway_rows_log::rows_arm(float::to_u32_c(ticks), float::to_u32_c(from)),
    );
    1
}

/// Read one highway parameter row.
pub fn highway_row(lua: &mut Lua) -> i32 {
    row::<320>(lua, false, highway_rows_log::row)
}

/// Finish the status buffer through the gate's row check even when the UI guard refuses.
pub fn camera_status(lua: &mut Lua) -> i32 {
    let mut out = [0; 8192];
    lua.push_status_row(c"region_camera_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        status::write(row, &status::read())
    });
    1
}
