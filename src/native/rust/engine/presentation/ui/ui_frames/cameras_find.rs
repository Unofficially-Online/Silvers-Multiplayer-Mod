//! Finding the map cameras (the universe's cameras whose controller shows a holomap), the read bank and the frame's
//! display offset.
use x4::{Address, image};

use super::c_api;
use x4::data;

/// The 9.00 RVA of `object`'s vtable when it lies in the image, else 0 (uif_vt).
pub fn vtable_rva(object: Address) -> u32 {
    if object.is_null() || !c_api::image_mapped() {
        return 0;
    }
    let Some(vtable) = c_api::sample_word(object) else {
        return 0;
    };
    let vtable = Address::new(vtable as usize);
    if vtable.value() < image::base() as usize || image::rva900_of(vtable) >= data::image::rva::END as usize {
        return 0;
    }
    image::rva900_of(vtable) as u32
}

/// The listed cameras that show a holomap into `cameras` / `holomaps` (at most their length); their count
/// (uif_map_cameras).
pub fn map_cameras(cameras: &mut [Address], holomaps: &mut [Address]) -> u32 {
    let capacity = cameras.len().min(holomaps.len()) as u32;
    let mut n = 0u32;
    if !c_api::image_mapped() {
        return 0;
    }
    let Some(universe) = c_api::sample_word(image::address(data::universe::global::INSTANCE.rva)) else {
        return 0;
    };
    let universe = Address::new(universe as usize);
    if universe.is_null() {
        return 0;
    }
    let Some(mut count) = c_api::sample_word(universe.offset(data::universe::proposed::CAMERA_COUNT.offset))
    else {
        return 0;
    };
    if count > u64::from(super::types::CAMERAS_MAX) {
        count = u64::from(super::types::CAMERAS_MAX);
    }
    let mut i = 0u64;
    while i < count && n < capacity {
        if let Some((camera, holomap)) = map_camera(universe, i) {
            cameras[n as usize] = camera;
            holomaps[n as usize] = holomap;
            n += 1;
        }
        i += 1;
    }
    n
}

/// The universe's camera `i` and its holomap when its controller is a map camera's with a behaving holomap.
fn map_camera(universe: Address, i: u64) -> Option<(Address, Address)> {
    let camera =
        Address::new(c_api::sample_word(universe.offset(data::universe::CAMERAS + 8 * i as usize))? as usize);
    if camera.is_null() {
        return None;
    }
    let controller =
        Address::new(c_api::sample_word(camera.offset(data::camera::MOVEMENT_CONTROLLER))? as usize);
    if vtable_rva(controller)
        != data::holo_map_camera_movement_controller::global::HOLOMAP_CAMERA_CONTROLLER_VTABLE.rva
    {
        return None;
    }
    let holomap = Address::new(c_api::sample_word(
        controller.offset(data::holo_map_camera_movement_controller::HOLOMAP_CAMERA_CONTROLLER_HOLOMAP),
    )? as usize);
    if vtable_rva(holomap) != data::holo_map::global::HOLOMAP_VTABLE.rva {
        return None;
    }
    let behavior = c_api::sample_word(holomap.offset(data::holo_map::HOLOMAP_BEHAVIOR))?;
    if behavior == 0 {
        return None;
    }
    Some((camera, holomap))
}

/// The bank the MoveWorker reads (0 or 1), 2 when unknown (uif_read_bank).
pub fn read_bank() -> u32 {
    let mut bank = 2u32;
    if c_api::image_mapped()
        && c_api::sample_u32_into(
            image::address(data::component::global::VIEW_CACHE_LATEST_INDEX.rva),
            &mut bank,
        )
        && bank <= 1
    {
        bank
    } else {
        2
    }
}

/// The frame's display offset: the midstep's, or the render-only frames' clock (uif_offset).
pub fn offset(midstep: bool) -> f64 {
    if midstep { c_api::midstep_s() } else { c_api::display_offset() }
}
