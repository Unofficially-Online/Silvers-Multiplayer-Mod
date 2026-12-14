//! Stop using stand-ins at teardown, then give back the installed camera sites when the passes permit.
use x4::data::universe;
use x4::{Address, CText, Ordering, image};

use super::super::c_api;
use super::super::passes_check::passes_idle;
use super::super::poses_latch;
use super::super::slots_locate::{
    k_manager_camera, manager_camera, manager2_camera, shadow_camera, shadow_player,
};
use super::super::state::STATE;
use super::super::stores::store_passes_apply;
use super::super::types::{CAMERA_IN_UNIVERSE, PLAYER_IN_UNIVERSE, SHADOW2, STANDINS};

/// A shadow slot inherits even a partial read of the game's pointer into a zeroed word.
fn original(address: Address) -> Address {
    let mut bytes = [0; 8];
    address.read_into(&mut bytes);
    Address::new(usize::from_ne_bytes(bytes))
}

/// Read the current native player and camera in order for a missing view or a world teardown.
pub fn original_pair() -> (Address, Address) {
    let universe = image::load_global(&universe::global::INSTANCE);
    if universe.is_null() {
        (Address::NULL, Address::NULL)
    } else {
        (original(universe.offset(PLAYER_IN_UNIVERSE)), original(universe.offset(CAMERA_IN_UNIVERSE)))
    }
}

/// Withdraw each manager's camera and put the current universe's own pointers into its shadow.
pub fn standins_off() {
    STATE.pose_side.swap(-1, Ordering::SeqCst);
    if c_api::page().is_null() {
        return;
    }
    let (player, camera) = original_pair();
    manager_camera().exchange_address(Address::NULL);
    manager2_camera().exchange_address(Address::NULL);
    shadow_player().exchange_address(player);
    shadow_camera().exchange_address(camera);
    c_api::page().offset(SHADOW2 + PLAYER_IN_UNIVERSE).exchange_address(player);
    c_api::page().offset(SHADOW2 + CAMERA_IN_UNIVERSE).exchange_address(camera);
    STATE.more.swap(0, Ordering::SeqCst);
    for k in 2..STANDINS as u32 {
        k_manager_camera(k).exchange_address(Address::NULL);
        c_api::page().offset(c_api::k_shadow(k) as usize + PLAYER_IN_UNIVERSE).exchange_address(player);
        c_api::page().offset(c_api::k_shadow(k) as usize + CAMERA_IN_UNIVERSE).exchange_address(camera);
    }
}

/// Keep installation state on busy passes or incomplete patch removal so a later stop can retry.
pub fn restore() {
    if c_api::installed() == 0 {
        return;
    }
    poses_latch::reset();
    c_api::give_back_effects();
    c_api::stop_scenes();
    STATE.shape_count.swap(-1, Ordering::SeqCst);
    standins_off();
    if c_api::patched() != 0 {
        if !passes_idle() {
            c_api::set_stage(CText::of(c"restore_busy"));
            return;
        }
        if STATE.field_stores.get() != 0 {
            store_passes_apply::stop();
        }
        if c_api::remove_patches() == 0 {
            return;
        }
        c_api::set_patched(0);
    }
    c_api::set_restored(1);
    c_api::set_installed(0);
    c_api::set_armed_groups(0);
    c_api::disarm_scenes();
    c_api::clear_before_refresh();
    c_api::clear_refresh_hold();
}
