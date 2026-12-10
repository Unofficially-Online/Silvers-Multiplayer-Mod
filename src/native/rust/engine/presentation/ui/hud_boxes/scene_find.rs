//! X4's scene: the pins of its update and of the camera's pre-pass, the scene of the target system's presentation
//! (with the UI's lock), the camera's view matrices emptied in a step's frame, a node's drawn position.
use x4::data::{anark_node, anark_scene, camera, ui_controller, universe};
use x4::{Address, image};

use super::c_api::{self, walk};
use super::state::STATE;
use super::types::SCENES_MAX;

/// The pins of X4's scene update and the camera's pre-pass, checked once; the function table filled when they
/// hold (C: hbox_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let update = &anark_scene::proposed::pin::UPDATE_START;
        let blocks = &camera::proposed::pin::PREPASS_WHOLE;
        let ok = c_api::image_mapped()
            && x4::mem::hash_ok_at(image::p(update.rva), update.size, update.sha())
            && x4::mem::hash_ok_at(image::p(blocks.rva), blocks.size, blocks.sha());
        if ok {
            c_api::functions_fill();
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}

/// The scene of `presentation` with X4's own update in its vtable, and the UI's lock to hold around its update
/// (None: a test's scene); None when there is none or the UI is not active (C: hbox_scene_of).
pub fn scene_of(presentation: Address) -> Option<(Address, Option<Address>)> {
    if presentation.is_null() {
        return None;
    }
    if let Some(scene_override) = STATE.scene_override.get() {
        let scene = scene_override(x4::c::Opaque::of_value(presentation.value()));
        return (!scene.is_null()).then_some((scene, None));
    }
    let ui = c_api::ui_object();
    if ui.is_null() {
        return None;
    }
    let controller = c_api::sample_address(ui.offset(walk::CONTROLLER)).filter(|a| !a.is_null())?;
    c_api::sample_byte(controller.offset(walk::ACTIVE)).filter(|active| *active != 0)?;
    let gameface = c_api::sample_address(controller.offset(walk::GAMEFACE)).filter(|a| !a.is_null())?;
    let manager = c_api::sample_address(gameface.offset(walk::MANAGER)).filter(|a| !a.is_null())?;
    let scenes = c_api::sample_address(manager.offset(walk::SCENES)).filter(|a| !a.is_null())?;
    let count = c_api::sample_u64(manager.offset(walk::COUNT)).filter(|count| *count <= SCENES_MAX)?;
    for i in 0..count {
        let Some(scene) = c_api::sample_address(scenes.offset(i as usize * 8)).filter(|a| !a.is_null())
        else {
            continue;
        };
        if c_api::sample_address(scene.offset(walk::OWNER)) != Some(presentation) {
            continue;
        }
        let vtable = c_api::sample_address(scene).filter(|a| !a.is_null())?;
        let update = c_api::sample_address(vtable.offset(walk::UPDATE_SLOT))?;
        if update.value() != c_api::scene_update_address() {
            return None;
        }
        return Some((scene, Some(ui.offset(ui_controller::proposed::LOCK))));
    }
    None
}

/// In a step's own frame: the player camera's view matrices made before slot 10 are emptied, so the boxes take the
/// drawn camera (C: hbox_camera_blocks).
pub fn camera_blocks() {
    if c_api::frame_open() || !c_api::image_mapped() {
        return;
    }
    let Some(universe) =
        c_api::sample_address(image::address(universe::global::INSTANCE.rva)).filter(|a| !a.is_null())
    else {
        return;
    };
    let Some(player_camera) =
        c_api::sample_address(universe.offset(universe::proposed::PLAYER_CAMERA)).filter(|a| !a.is_null())
    else {
        return;
    };
    if c_api::sample_u64(player_camera.offset(camera::VIEW_BLOCK_CACHE)).is_none_or(|blocks| blocks == 0) {
        return;
    }
    c_api::camera_prepass(player_camera);
    STATE.blocks_n.bump();
}

/// The drawn position of `element`'s scene node, when readable and finite (C: hbox_node_xy).
pub fn node_xy(element: Address) -> Option<[f32; 2]> {
    if element.is_null() {
        return None;
    }
    let node = c_api::sample_address(element.offset(walk::NODE)).filter(|a| !a.is_null())?;
    c_api::sample_xy(node.offset(anark_node::proposed::POSITION))
        .filter(|xy| xy[0].is_finite() && xy[1].is_finite())
}
