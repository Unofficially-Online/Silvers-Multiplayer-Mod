//! Prepare the complete bank before publishing it, then restore only a bank whose mark still holds.
use x4::Address;

use super::types::{Bank, Pose, Table};
use super::{c_api, x4_needs};

/// Save every current pose, keeping the four padding lanes when computing the pose to draw.
fn prepare(n: u32, table: &Table, bytes: &Bank, change: &Pose) {
    for i in 0..table.count {
        let mut raw = c_api::entry(bytes, i);
        let result = c_api::compose(change, &c_api::pose(&raw));
        c_api::save_pose(n, i, &raw);
        c_api::write_pose(&result, &mut raw);
        c_api::save_written(n, i, &raw);
    }
}

/// Save the eye on render-only frames and install the mark before the first engine write.
pub fn apply(camera: Address, table: &Table, bank: u32, bytes: &Bank, change: &Pose, render: bool) {
    let n = c_api::camera_count();
    c_api::set_held_camera(n, camera);
    c_api::set_entries(n, table.entries);
    c_api::set_held_count(n, table.count);
    prepare(n, table, bytes, change);
    if !render && c_api::word(camera.offset(x4_needs::BLOCKS)).is_some_and(|blocks| blocks != 0) {
        c_api::bump_cached();
    }
    let eye = render && c_api::read_eye(n, camera.offset(x4_needs::EYE)) != 0;
    c_api::set_eye(n, i32::from(eye));
    c_api::mark(n, camera, table, bank, bytes);
    for i in 0..table.count {
        c_api::mark_pose(n, i);
    }
    for i in 0..table.count {
        x4_needs::pose_at(table.entries, i as usize).store_plain(c_api::written(n, i));
    }
    c_api::bump_camera_count();
    c_api::bump_written();
}

/// Restore in reverse camera order and in forward entry order within each camera.
pub fn leave(entered: bool) {
    if !entered {
        return;
    }
    for n in (0..c_api::camera_count()).rev() {
        if c_api::kept(n) == 0 {
            c_api::bump_foreign();
            continue;
        }
        let mut i = 0;
        while i < c_api::held_count(n) {
            x4_needs::pose_at(c_api::entries(n), i as usize).store_plain(c_api::saved(n, i));
            i += 1;
        }
        c_api::bump_restores();
        if c_api::eye_saved(n) != 0 {
            c_api::held_camera(n).offset(x4_needs::EYE).store_plain(c_api::eye_bytes(n));
            c_api::bump_eye();
        }
    }
    c_api::clear_cameras();
    c_api::set_open(0);
}
