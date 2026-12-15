//! The pass text is built separately, with raw snprintf widths for the stall and camera subrows.
use x4::data::{camera, universe};
use x4::{Address, Row, image, mem};

use super::c_api::{self, PassRef};
use super::join_apply;
use super::types::{FRAMES, OBSERVE, SYNC};

/// Read the camera's complete local pose before the mode and hash the unchanged bytes in order.
pub fn camera_hash(mode: &mut u32) -> u64 {
    *mode = u32::MAX;
    let Some(universe) = image::read_global::<Address>(&universe::global::INSTANCE) else {
        return 0;
    };
    if universe.is_null() {
        return 0;
    }
    let Some(camera) = universe.offset(universe::proposed::PLAYER_CAMERA).read::<Address>() else {
        return 0;
    };
    if camera.is_null() {
        return 0;
    }
    let Some(local) = camera.offset(camera::OFFSET).read::<[u8; 64]>() else {
        return 0;
    };
    if !mem::read_into(camera.offset(camera::MODE).as_c(), mode) {
        return 0;
    }
    let mut hash = 0xcbf29ce484222325_u64;
    for byte in local {
        hash = (hash ^ u64::from(byte)).wrapping_mul(0x100000001b3);
    }
    hash
}

/// The first stack word follows a colon, later words a comma.
fn stall(pass: PassRef, out: &mut [u8]) {
    let mut row = Row::begin(out);
    row.format_u64(c"%llu", pass.fields().stall_tick.get());
    row.format_u64(c":%llu", pass.fields().stall_ms.get());
    row.format_u32(c":%08x", pass.fields().stall_rip.get());
    for i in 0..FRAMES {
        if i >= pass.fields().stall_depth.get() as usize || row.end() <= 0 {
            break;
        }
        let format = if i == 0 { c":%x" } else { c",%x" };
        row.format_u32(format, pass.fields().stall_stack.get()[i]);
    }
}

/// Shared counters for the traffic and region rows, also called on arbitrary C test records.
pub fn pass_text(pass: PassRef, row: &mut Row<'_>) -> i32 {
    let mut description = [0; 160];
    stall(pass, &mut description);
    row.u64("joins", pass.fields().joins.get());
    row.u64("busy", pass.fields().busy.get());
    row.u64("unknown", pass.fields().unknown.get());
    row.u64("absent", pass.fields().absent.get());
    row.u64("wait_us", pass.fields().wait_us.get());
    row.u64("max_wait_us", pass.fields().max_wait_us.get());
    row.u64("total_wait_us", pass.fields().total_wait_us.get());
    row.hex64("word", pass.fields().word.get());
    row.u64("draws", pass.fields().draws.get());
    row.u64("total_draws", pass.fields().total_draws.get());
    row.u64("draws_unknown", pass.fields().draws_unknown.get());
    row.u64("seeds", pass.fields().seeds.get());
    row.u64("stalls", pass.fields().stalls.get());
    row.chars("stall", if pass.fields().stalls.get() != 0 { &description } else { b"-" });
    row.end()
}

/// Format camera and pass data before writing anything into the caller's buffer.
fn common(row: &mut Row<'_>, pass: PassRef) -> bool {
    let mut mode = 0;
    let hash = camera_hash(&mut mode);
    let mut camera = [0; 40];
    if hash == 0 {
        camera[0] = b'-';
    } else {
        let mut camera = Row::begin(&mut camera);
        camera.format_u32(c"%u:", mode);
        camera.format_u64(c"%016llx", hash);
    }
    let mut text = [0; 512];
    if pass_text(pass, &mut Row::begin(&mut text)) == 0 {
        return false;
    }
    let mode = match pass.fields().mode.get() {
        SYNC => "sync",
        OBSERVE => "observe",
        _ => "off",
    };
    row.text("mode", mode);
    row.int("armed", c_api::active_value());
    row.int("installed", c_api::INSTALLED.get());
    if !pass.is_region() {
        let frame = c_api::FRAME.get();
        row.u64("frame", if frame == u64::MAX { 0 } else { frame });
        row.i64("tries", c_api::frame_try());
        row.i64("skips", c_api::frame_failed());
        row.i64("total_tries", c_api::try_total());
        row.i64("total_skips", c_api::try_failed());
        row.u64("first_skip", c_api::FIRST_SKIP.get());
    }
    row.word("").append_chars(&text);
    row.key("worker").append_i64(c_api::worker_waits()).append_text("/").append_i64(c_api::worker_wakes());
    row.chars("camera", &camera);
    row.int("restored", c_api::RESTORED.get());
    row.ctext("stage", c_api::stage());
    row.i64("failures", c_api::failures());
    true
}

/// Finish the traffic row with stride, shutdown and player cleanup statistics.
pub fn traffic(row: &mut Row<'_>) -> i32 {
    if !common(row, c_api::traffic()) {
        return 0;
    }
    row.uint("stride", join_apply::stride_now());
    row.u64("stride_skips", c_api::SKIPS.get());
    row.u64("teardown_gives", c_api::GIVES.get());
    row.int("quit_site", c_api::QUIT_DONE.get());
    row.u64("quit_waits", c_api::QUIT_WAITS.get());
    row.u64("quit_gives", c_api::QUIT_GIVES.get());
    row.key("player_gone").append_ctext(c_api::gone_stage());
    row.append_text("/").append_i64(c_api::gone_passed());
    row.append_text("/").append_i64(c_api::gone_skipped());
    // X4MP_TRAFFIC_NOWAIT only: the row is unchanged without it
    if c_api::NOWAIT.get() != 0 {
        row.uint("nowait", c_api::NOWAIT.get());
        row.key("late").append_u64(c_api::LATE_DEFERS.get());
        row.append_text("/").append_u64(c_api::LATE_JOINS.get());
        row.append_text("/").append_u64(c_api::LATE_BAD.get());
        row.int("pending", i32::from(join_apply::late_pending()));
    }
    row.end()
}

/// Finish the region row with pose counters in the order used by region_camera.
pub fn region(row: &mut Row<'_>) -> i32 {
    if !common(row, c_api::region()) {
        return 0;
    }
    row.int("pose_site", c_api::POSE_DONE.get());
    row.key("pose").append_i64(c_api::pose_latches());
    row.append_text("/").append_i64(c_api::pose_skips());
    row.append_text("/").append_i64(c_api::pose_hits());
    row.append_text("/").append_i64(c_api::pose_composed());
    row.append_text("/").append_i64(c_api::pose_native());
    row.append_text("/").append_i64(c_api::pose_other_time());
    row.append_text("/").append_i64(c_api::pose_stale());
    row.text("start", if c_api::OWN.get() != 0 { "join" } else { "frame" });
    row.u64("starts", c_api::STARTS.get());
    row.u64("started_outside", c_api::OUTSIDE.get());
    row.u64("outside_tick", c_api::OUTSIDE_TICK.get());
    row.end()
}
