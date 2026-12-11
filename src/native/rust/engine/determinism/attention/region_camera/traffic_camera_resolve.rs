//! The policy's mass traffic hooks that place things around a camera (C's rc_camera_k, rc_is_camera2,
//! rc_zone_test, rc_lane_camera): for a stand-in camera other than view point 1's, the answer comes from the
//! simulation's transforms of that stand-in's view point in its own Cluster or frame zone; for any other camera X4
//! answers. X4's traffic pass threads call them through the call stubs.
use x4::data::camera;
use x4::{Address, Ordering};

use super::c_api::{
    call_native_lane_camera, call_native_zone_test, k_cameras, page, pick_rows_ticks, policy, stub_count,
};
use super::object_standin_resolve::k_cluster_of;
use super::pick_rows_log::{Extra, note};
use super::state::STATE;
use super::transform_get::{thread_time, transform_in};
use super::types::{CAMERA_SIZE, STANDINS, call, object};

/// The policy row's site of the zone test.
const ZONE_TEST_ROW: u32 = 0x103;
/// The policy row's site of the lane camera.
const LANE_CAMERA_ROW: u32 = 0x104;

/// The stand-in a camera of our page belongs to (either of its pair): 1..7, 0 for view point 1's or any other.
pub fn camera_k(standin: Address) -> i32 {
    let page = page();
    if page.is_null() || standin.is_null() {
        return 0;
    }
    for k in 1..STANDINS as u32 {
        let first = page.offset(k_cameras(k) as usize);
        if standin == first || standin == first.offset(CAMERA_SIZE) {
            let more = STATE.more.load(Ordering::Relaxed);
            return if k == 1 || (k as i32) < 2 + more { k as i32 } else { 0 };
        }
    }
    0
}

/// A stand-in camera other than view point 1's.
pub fn is_camera2(standin: Address) -> bool {
    camera_k(standin) != 0
}

/// The view point a stand-in camera is anchored at (its anchor word, as rc_write_camera wrote it).
fn anchor_of(standin: Address) -> Address {
    Address::new(standin.offset(camera::ANCHOR).load_plain::<usize>())
}

/// The pass's zone test (call 12): for stand-in k the component's transform in stand-in k's Cluster, its
/// translation made relative to the view point's (rows as they are); else X4's test. `out` takes 16 floats.
pub fn zone_test(component: Address, out: Address, standin: Address) {
    stub_count(call::ZONE_TEST);
    let k = if policy() != 0 { camera_k(standin) } else { 0 };
    let two = k != 0;
    let cluster = if k != 0 { k_cluster_of(k as u32) } else { Address::NULL };
    let view_point = if two { anchor_of(standin) } else { Address::NULL };
    if two && !view_point.is_null() && !cluster.is_null() && !component.is_null() {
        let now = thread_time();
        let a = transform_in(component, now, cluster);
        let b = transform_in(view_point, now, cluster);
        out.store_plain(a.m);
        out.store_plain([a.m[0] - b.m[0], a.m[1] - b.m[1], a.m[2] - b.m[2], 0.0f32]);
    } else {
        call_native_zone_test(component, out, standin);
    }
    if rows_open_for(standin) {
        note(
            ZONE_TEST_ROW,
            component,
            object::R12,
            i32::from(two),
            Extra::Position(out.load_plain::<[f32; 3]>()),
        );
    }
}

/// The lane builder's camera in the frame zone (call 13): for a stand-in other than view point 1's, its view
/// point's transform in the frame zone into `out` (answered: `out`); else X4's answer.
pub fn lane_camera(standin: Address, out: Address, frame_zone: Address) -> Address {
    stub_count(call::LANE_CAMERA);
    let two = policy() != 0 && is_camera2(standin);
    let view_point = if two { anchor_of(standin) } else { Address::NULL };
    let answer = if two && !view_point.is_null() && !frame_zone.is_null() {
        out.store_plain(transform_in(view_point, thread_time(), frame_zone).m);
        out
    } else {
        call_native_lane_camera(standin, out, frame_zone)
    };
    if rows_open_for(standin) {
        note(
            LANE_CAMERA_ROW,
            frame_zone,
            object::R12,
            i32::from(two),
            Extra::Position(out.load_plain::<[f32; 3]>()),
        );
    }
    answer
}

/// C's `rc_pick_rows_ticks && camera`: rows are kept and a camera was asked about.
fn rows_open_for(standin: Address) -> bool {
    pick_rows_ticks() != 0 && !standin.is_null()
}
