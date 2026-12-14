//! Double-buffered cameras shared by the worker and readers of each shadow universe.
use core::sync::atomic::fence;

use x4::c::Opaque;
use x4::data::{class_id, component, zone};
use x4::{Address, Ordering};

use super::super::ancestors_find::ancestor;
use super::super::c_api;
use super::super::checks::patches_restore::original_pair;
use super::super::slots_locate::{
    k_manager_camera, manager_camera, manager2_camera, shadow_camera, shadow_player,
};
use super::super::standin_camera_write::write_camera;
use super::super::state::STATE;
use super::super::types::{CAMERA_IN_UNIVERSE, CAMERA_SIZE, CAMERAS, CAMERAS2, PLAYER_IN_UNIVERSE, SHADOW2};

/// Select the inactive camera in one of the pairs on the shared page.
fn buffer(offset: usize, next: u32) -> Address {
    c_api::page().offset(offset + next.wrapping_mul(CAMERA_SIZE as u32) as usize)
}

/// Read a first shadow slot at the time it is copied.
fn pointer(slot: Address) -> Address {
    Address::new(slot.load_plain::<usize>())
}

/// Write the whole camera before the player, the shadow camera and finally the manager become visible.
fn publish(camera: Address, point: Address, shadow: usize, manager: Address) {
    write_camera(camera, Opaque::of_value(point.value()));
    fence(Ordering::SeqCst);
    c_api::page().offset(shadow + PLAYER_IN_UNIVERSE).exchange_address(point);
    c_api::page().offset(shadow + CAMERA_IN_UNIVERSE).exchange_address(camera);
    manager.exchange_address(camera);
}

/// Unused shadow universes inherit both pointers from the first, including a native fallback.
fn inherit(shadow: usize) {
    c_api::page().offset(shadow + PLAYER_IN_UNIVERSE).exchange_address(pointer(shadow_player()));
    c_api::page().offset(shadow + CAMERA_IN_UNIVERSE).exchange_address(pointer(shadow_camera()));
}

/// Without a latched point retain the previous ancestors and restore the game's own player and camera.
pub fn native() {
    let (player, camera) = original_pair();
    manager_camera().exchange_address(Address::NULL);
    shadow_player().exchange_address(player);
    shadow_camera().exchange_address(camera);
    c_api::count_native_frame();
}

/// The first point records the cluster before the sector.
pub fn first(point: Address) {
    let camera = buffer(CAMERAS, c_api::next_camera());
    c_api::set_view_zone(ancestor(point, zone::CLASS_ZONE));
    c_api::set_view_sector(ancestor(point, class_id::proposed::CLUSTER));
    c_api::set_view_sector58(ancestor(point, component::CLASS_SECTOR));
    publish(camera, point, super::super::types::SHADOW, manager_camera());
    c_api::toggle_first();
}

/// The second point records the sector before the cluster, even when both points share a sector.
pub fn second(point: Option<Address>) {
    let Some(point) = point else {
        manager2_camera().exchange_address(Address::NULL);
        c_api::clear_second_ancestors();
        inherit(SHADOW2);
        return;
    };
    let camera = buffer(CAMERAS2, STATE.second_buffer.get());
    c_api::set_vp2_zone(ancestor(point, zone::CLASS_ZONE));
    c_api::set_vp2_sector(ancestor(point, component::CLASS_SECTOR));
    c_api::set_vp2_cluster(ancestor(point, class_id::proposed::CLUSTER));
    publish(camera, point, SHADOW2, manager2_camera());
    STATE.second_buffer.set(STATE.second_buffer.get() ^ 1);
    c_api::count_second_update();
}

/// Record the sector already found in the selection pass and publish its remaining two ancestors.
pub fn extra(k: u32, point: Address, sector: Address) {
    let index = k as usize;
    let camera = buffer(c_api::k_cameras(k) as usize, STATE.k_next.at(index));
    let zone = ancestor(point, zone::CLASS_ZONE);
    STATE.k_zone.set_at(index, Opaque::of_value(zone.value()));
    STATE.k_sector.set_at(index, Opaque::of_value(sector.value()));
    let cluster = ancestor(point, class_id::proposed::CLUSTER);
    STATE.k_cluster.set_at(index, Opaque::of_value(cluster.value()));
    publish(camera, point, c_api::k_shadow(k) as usize, k_manager_camera(k));
    STATE.k_next.set_at(index, STATE.k_next.at(index) ^ 1);
}

/// Withdraw an unused manager before clearing its ancestors and copying the first shadow.
pub fn withdraw(k: u32) {
    k_manager_camera(k).exchange_address(Address::NULL);
    STATE.k_zone.set_at(k as usize, Opaque::of_value(0));
    STATE.k_cluster.set_at(k as usize, Opaque::of_value(0));
    STATE.k_sector.set_at(k as usize, Opaque::of_value(0));
    inherit(c_api::k_shadow(k) as usize);
}
