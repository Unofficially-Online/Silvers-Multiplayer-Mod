//! The stand-ins' answers behind the call stubs for the camera queries (C's rc_camera_zone, rc_camera_sector,
//! rc_active_camera, the scene calls 6..10, rc_context_events, rc_two_sectors, rc_is_class): while a stand-in is
//! set, X4's camera-centred reads get the stand-in's zone, Cluster or camera (the policy's stand-in for the object
//! where the call carries one); otherwise X4 answers. Called on X4's threads (simulation, region and traffic
//! passes) through the stubs.
use x4::c::Opaque;
use x4::data::class_id;
use x4::{Address, os};

use super::c_api::{
    call_native_active, call_native_context, call_native_out, context_skipped_count, page, pick_rows_ticks,
    policy, stub_count, view_sector, view_sector58, view_zone, vp2_sector, vp2_zone,
};
use super::object_standin_resolve::{k_cluster_of, object_k};
use super::pick_rows_log::{Extra, note};
use super::slots_locate::{k_manager_camera, manager_camera, manager2_camera};
use super::state::STATE;
use super::types::{CAMERA_IN_UNIVERSE, CAMERA_SIZE, CAMERAS, object};
use super::views::field_views_filter::highway_zone;
use super::world_watch::{standin, universe_now};

/// The stub of the camera's zone.
const CAMERA_ZONE_CALL: u32 = 0;
/// The stub of the camera's Cluster.
const CAMERA_SECTOR_CALL: u32 = 1;
/// The stub of the active camera (traffic).
const ACTIVE_CAMERA_CALL: u32 = 2;
/// The stub of the scene choice's active camera.
const SCENE_ACTIVE_CALL: u32 = 8;
/// The stub of SetParent's camera context call (C's RC_CONTEXT_CALL).
pub const CONTEXT_CALL: u32 = 11;
/// The policy row's site of the camera's Cluster.
const CAMERA_SECTOR_ROW: u32 = 0x101;
/// The policy row's site of the active camera.
const ACTIVE_CAMERA_ROW: u32 = 0x102;

/// X4's IsClass of an object that may be gone, both reads guarded (C's rc_is_class): false when unreadable.
pub fn is_class(object: Address, class: u32) -> bool {
    let Some(component) = object.component() else {
        return false;
    };
    component.is_class_fn().is_some_and(|test| super::c_api::class_test(test, object, class))
}

/// View point 2 is latched in a Sector other than view point 1's, with the policy on.
pub fn two_sectors() -> bool {
    policy() != 0
        && !standin(manager2_camera()).is_null()
        && !vp2_sector().is_null()
        && vp2_sector() != view_sector58()
}

/// The camera's zone (call 0): the stand-in's (with field_fill 'views' and view point 1 in a highway zone, another
/// view point's), noting this thread's Field::vfunc10 for the views part; else X4's.
pub fn camera_zone(unused: Opaque, out: Address) -> Address {
    stub_count(CAMERA_ZONE_CALL);
    if standin(manager_camera()).is_null() {
        return call_native_out(CAMERA_ZONE_CALL, unused, out);
    }
    let mut zone = view_zone();
    STATE.fv_thread.set(os::thread_id());
    STATE.fv_camera.set(Default::default());
    STATE.fv_highway.set(0);
    if STATE.fill_views.get() != 0 && !zone.is_null() && is_class(address(zone), class_id::proposed::HIGHWAY)
    {
        let other = Opaque::of_value(highway_zone().value());
        if !other.is_null() {
            zone = other;
            STATE.fv_highway.set(1);
        }
    }
    out.store_plain(zone.value());
    out
}

/// The camera's Cluster for an object (call 1, the object from r12): the policy's stand-in k's Cluster, else the
/// stand-in's (view point 1's Cluster), else X4's.
pub fn camera_sector(unused: Opaque, out: Address, object_at: Address) -> Address {
    stub_count(CAMERA_SECTOR_CALL);
    let k = object_k(object_at, object::R12);
    if policy() != 0 && pick_rows_ticks() != 0 && !object_at.is_null() {
        note(CAMERA_SECTOR_ROW, object_at, object::R12, k, Extra::None);
    }
    if k != 0 {
        out.store_plain(k_cluster_of(k as u32).value());
        return out;
    }
    if !standin(manager_camera()).is_null() {
        out.store_plain(view_sector().value());
        return out;
    }
    call_native_out(CAMERA_SECTOR_CALL, unused, out)
}

/// The active camera for a traffic object (call 2): the policy's stand-in camera, else the stand-in, else X4's.
pub fn active_camera(traffic: Address) -> Address {
    stub_count(ACTIVE_CAMERA_CALL);
    let camera = standin(manager_camera());
    let k = if camera.is_null() { 0 } else { object_k(traffic, object::R12_TRAFFIC) };
    if policy() != 0 && pick_rows_ticks() != 0 && !traffic.is_null() {
        note(ACTIVE_CAMERA_ROW, traffic, object::R12_TRAFFIC, k, Extra::None);
    }
    if k != 0 {
        return if k == 1 { standin(manager2_camera()) } else { standin(k_manager_camera(k as u32)) };
    }
    if camera.is_null() { call_native_active(ACTIVE_CAMERA_CALL) } else { camera }
}

/// What a scene call answers while view point 2's stand-in is set.
#[derive(Clone, Copy)]
pub enum SceneAnswer {
    /// View point 2's Sector.
    Sector,
    /// View point 2's zone.
    Zone,
}

/// A scene choice's ancestor call (6, 7, 9, 10): view point 2's Sector or zone while its stand-in is set.
pub fn scene_ancestor(call: u32, unused: Opaque, out: Address, answer: SceneAnswer) -> Address {
    stub_count(call);
    if standin(manager2_camera()).is_null() {
        return call_native_out(call, unused, out);
    }
    let value = match answer {
        SceneAnswer::Sector => vp2_sector(),
        SceneAnswer::Zone => vp2_zone(),
    };
    out.store_plain(value.value());
    out
}

/// The scene choice's active camera (call 8): view point 2's stand-in, else X4's.
pub fn scene_active() -> Address {
    stub_count(SCENE_ACTIVE_CALL);
    let camera = standin(manager2_camera());
    if camera.is_null() { call_native_active(SCENE_ACTIVE_CALL) } else { camera }
}

/// SetParent's camera context call (call 11): a stand-in camera of view point 1 is replaced by the live universe
/// camera, as natively; none -> no events (counted).
pub fn context_events(camera: Address, old_parent: Opaque, new_parent: Opaque) {
    stub_count(CONTEXT_CALL);
    let mut camera = camera;
    let page = page();
    if !page.is_null() && (camera == page.offset(CAMERAS) || camera == page.offset(CAMERAS + CAMERA_SIZE)) {
        let universe = universe_now();
        camera = Address::NULL;
        if !universe.is_null() {
            camera = Address::new(universe.offset(CAMERA_IN_UNIVERSE).read::<usize>().unwrap_or(0));
        }
        if camera.is_null() {
            context_skipped_count();
            return;
        }
    }
    call_native_context(camera, old_parent, new_parent);
}

/// A pointer C gave as an address.
fn address(pointer: Opaque) -> Address {
    Address::new(pointer.value())
}
