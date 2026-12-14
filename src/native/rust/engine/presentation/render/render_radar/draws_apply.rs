//! Inside the render step, measure every radar camera and turn only those whose model fits.
use x4::{CText, os};

use super::types::{Bank, CAMERAS, Camera, Pose, Table};
use super::{
    banks_apply, c_api, cameras_read, changes_compute, control_arm, models_resolve, ships_find, x4_needs,
};

/// Reconstruct the refill frame before comparing the simulated and drawn rotations.
fn correction(camera: Camera, table: &Table, bank: u32, bytes: &Bank) -> Option<Pose> {
    let Some(ship) = ships_find::displaced(camera.focus, bank) else {
        c_api::set_ship(x4::Address::NULL);
        c_api::bump_no_focus();
        return None;
    };
    c_api::set_ship(ship.object);
    let Some(zone) = c_api::pointer(c_api::view_cache(ship.object, bank)).filter(|p| !p.is_null()) else {
        c_api::bump_table();
        return None;
    };
    c_api::set_zone(zone);
    let original = cameras_read::original(camera.object, table, bytes);
    let z = (1..table.count).find(|&i| c_api::key(&original, i) == zone).unwrap_or(0);
    c_api::set_zone_at(z);
    if z == 0 {
        c_api::bump_frame_miss();
        return None;
    }
    if !cameras_read::finite(bytes, &original, table.count) {
        c_api::bump_table();
        return None;
    }
    let Some(offset) = c_api::sample_pose(camera.controller.offset(x4_needs::OFFSET)).filter(c_api::finite)
    else {
        c_api::bump_table();
        return None;
    };
    let offset = c_api::pose(&offset);
    let zone = c_api::pose(&c_api::entry(&original, z));
    let simulated = c_api::pose(&ship.simulated);
    let drawn = c_api::pose(&ship.drawn);
    let model = models_resolve::resolve(&original, z, ship.object, &offset, zone, simulated, &drawn)?;
    changes_compute::change(&model, &offset, camera.map, bytes)
}

/// Name cameras on idle frames and publish the open flag only after at least one bank was written.
pub fn enter() -> bool {
    c_api::clear_cameras();
    if c_api::armed() == 0
        || c_api::active_interlocked() == 0
        || c_api::session_active() == 0
        || c_api::base().is_null()
    {
        return false;
    }
    if c_api::open() != 0 {
        c_api::bump_nested();
        return control_arm::fail(CText::of(c"nested"));
    }
    c_api::bump_calls();
    let displaced = (c_api::display_open() != 0 && c_api::swap_count() != 0) || c_api::prediction_open() != 0;
    if !displaced {
        c_api::bump_idle();
    }
    let Some(view) = cameras_read::view() else {
        c_api::bump_table();
        return false;
    };
    let render = c_api::frame_open() != 0;
    for index in 0..view.count {
        let Some(camera) = cameras_read::camera(&view, index) else {
            continue;
        };
        let mut bytes = [0; size_of::<Bank>()];
        let Some(table) = cameras_read::snapshot(camera.object, view.bank, &mut bytes) else {
            c_api::bump_table();
            continue;
        };
        if !displaced {
            continue;
        }
        let Some(change) = correction(camera, &table, view.bank, &bytes) else {
            continue;
        };
        if c_api::camera_count() >= CAMERAS {
            c_api::bump_full();
            break;
        }
        banks_apply::apply(camera.object, &table, view.bank, &bytes, &change, render);
    }
    if c_api::camera_count() == 0 {
        return false;
    }
    c_api::set_open_thread(os::thread_id());
    c_api::set_open(1);
    c_api::set_stage(CText::of(c"live"));
    true
}
