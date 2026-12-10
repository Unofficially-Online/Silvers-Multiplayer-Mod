//! Is the player camera under this client's slot ship, and is its view-block cache in use before slot 10 (frame.h's
//! predict_camera_sample)? Counted once per tick for the present mode's later stages; guarded reads (UI thread).
use x4::data::{camera, component, universe};
use x4::{Address, image};

use super::c_api;
use super::state::STATE;
use super::types::CAMERA_DEPTH;

/// The player camera's attachment and its view-block cache word; None when a read fails or a pointer is NULL.
fn camera_read() -> Option<(Address, u64)> {
    let universe = image::read_global::<Address>(&universe::global::INSTANCE).filter(|u| !u.is_null())?;
    let camera =
        universe.offset(universe::proposed::PLAYER_CAMERA).read::<Address>().filter(|c| !c.is_null())?;
    let cached = camera.offset(camera::VIEW_BLOCK_CACHE).read::<u64>()?;
    let attached = camera.offset(camera::ANCHOR).read::<Address>()?;
    Some((attached, cached))
}

/// predict_camera_sample: counts one tick's camera answers for this client's slot.
pub fn sample() {
    let slot = c_api::gate_slot();
    if slot < 1 || slot > c_api::slot_count() {
        return;
    }
    let object = c_api::slot_object(slot - 1);
    let Some((mut attached, cached)) = camera_read() else {
        STATE.camera.unreadable.bump();
        return;
    };
    STATE.camera.samples.bump();
    if cached != 0 {
        STATE.camera.cached.bump();
    }
    let mut depth = 0;
    while !attached.is_null() && !object.is_null() && depth < CAMERA_DEPTH {
        if attached == object {
            STATE.camera.on_ship.bump();
            break;
        }
        match attached.offset(component::PARENT.offset).read::<Address>() {
            Some(parent) => attached = parent,
            None => break,
        }
        depth += 1;
    }
}
