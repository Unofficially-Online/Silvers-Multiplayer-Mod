//! The docks' extra records: a dock's records beyond the component's two body slots get a role (scene x
//! layer) from their live Jolt body (C's shape_body_slot, shape_extra_role). Never seeded from an address or
//! a process-local BodyID.
use x4::data::{
    jolt_body, jolt_body_id, jolt_body_lock_interface, jolt_body_manager, physics_body, physics_body_record,
    physics_scene, physics_system,
};
use x4::{Address, image};

use super::state::STATE;
use super::types::*;

/// The scenes a role names, in C's order: main, cutscene, the third.
const SCENE_GLOBALS: [&x4::facts::Global; SCENES] =
    [&physics_scene::global::MAIN, &physics_scene::global::CUTSCENE, &physics_scene::global::THIRD];

/// Where a BodyID's slot stands in a Jolt body manager (C's shape_body_slot's answers).
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum BodySlot {
    /// The slot holds exactly this body (C's 1).
    Holds,
    /// The body is gone: a free slot or a later generation (C's 0).
    Gone,
    /// Unreadable or out of range (C's -1).
    Unknown,
}

/// The body pointer in the manager's slot of `body_id`; None when the count or the slot is unreadable or the
/// index lies outside the count.
fn slot_body(manager: Address, body_id: u32) -> Option<Address> {
    let count = manager.offset(jolt_body_manager::BODIES_SIZE).read::<u64>()?;
    let index = body_id & jolt_body_id::proposed::INDEX_MASK;
    if count > u64::from(jolt_body_manager::proposed::MAX) || u64::from(index) >= count {
        return None;
    }
    let bodies = manager.offset(jolt_body_manager::proposed::BODIES).read::<Address>()?;
    if bodies.is_null() {
        return None;
    }
    bodies.offset(index as usize * 8).read::<Address>()
}

/// A body pointer that is no body: NULL or a free-list link (bit 0).
fn is_free(body: Address) -> bool {
    body.is_null() || body.value() & jolt_body_manager::proposed::FREE_SLOT_BIT as usize != 0
}

/// The state of `body_id`'s slot in `manager` (C's shape_body_slot).
pub fn body_slot(manager: Address, body_id: u32) -> BodySlot {
    let Some(body) = slot_body(manager, body_id) else {
        return BodySlot::Unknown;
    };
    if is_free(body) {
        return BodySlot::Gone;
    }
    match body.offset(jolt_body::proposed::ID).read::<u32>() {
        None => BodySlot::Unknown,
        Some(actual) if actual == body_id => BodySlot::Holds,
        Some(_) => BodySlot::Gone,
    }
}

/// The pointer at `at`; None when unreadable or NULL.
fn pointer_at(at: Address) -> Option<Address> {
    at.read::<Address>().filter(|pointer| !pointer.is_null())
}

/// The record's scene among the three known ones; None when it is none of them or more than one global holds
/// it.
fn scene_role(scene: Address) -> Option<usize> {
    let mut role = None;
    for (i, global) in SCENE_GLOBALS.iter().enumerate() {
        if image::read_global::<Address>(global) == Some(scene) {
            if role.is_some() {
                return None;
            }
            role = Some(i);
        }
    }
    role
}

/// What the record's live Jolt body says: its BodyID, the body manager, the role (scene x layer); None when a
/// read fails or the body is not exactly this record's.
fn record_role(dock: usize, record: Address) -> Option<(u32, Address, usize)> {
    let object = record.offset(physics_body_record::proposed::OWNER.offset).read::<Address>()?;
    if object != STATE.dock_objects.at(dock) {
        return None;
    }
    if object.offset(x4::data::component::RUNTIME_ID.offset).read::<u64>()? != STATE.dock_ids.at(dock) {
        return None;
    }
    let wrapper = record.offset(physics_body_record::proposed::BODY).read::<Address>()?;
    if wrapper.is_null() {
        return None;
    }
    let body_id = wrapper.offset(physics_body::proposed::ID).read::<u32>()?;
    if body_id == jolt_body_id::proposed::INVALID {
        return None;
    }
    let scene = record.offset(physics_body_record::proposed::SCENE).read::<Address>()?;
    if scene.is_null() {
        return None;
    }
    let scene_role = scene_role(scene)?;
    let system = pointer_at(scene.offset(physics_scene::proposed::SYSTEM))?;
    let interface = pointer_at(system.offset(physics_system::BODY_INTERFACE_NO_LOCK_LOCK_INTERFACE))?;
    let manager = pointer_at(interface.offset(jolt_body_lock_interface::proposed::MANAGER))?;
    let body = slot_body(manager, body_id)?;
    if is_free(body) || body.offset(jolt_body::proposed::ID).read::<u32>()? != body_id {
        return None;
    }
    if body.offset(jolt_body::proposed::USER_DATA).read::<Address>()? != record {
        return None;
    }
    let layer = body.offset(jolt_body::proposed::OBJECT_LAYER).read::<u16>()?;
    if layer >= LAYERS {
        return None;
    }
    Some((body_id, manager, scene_role * LAYERS as usize + layer as usize))
}

/// The record number (2 + role) of dock `dock`'s record, its role (re-)registered; None fails closed. A role
/// takes a new body only when its old one is provably gone; the role keys the stream (C's shape_extra_role).
pub fn extra_role(dock: u32, record: Address) -> Option<u32> {
    if dock as usize >= DOCKS || record.is_null() {
        return None;
    }
    let dock = dock as usize;
    let (body_id, manager, role) = record_role(dock, record)?;
    let mut entry = STATE.extra.at2(dock, role);
    if !entry.record.is_null() && (entry.record != record || entry.body_id != body_id) {
        if entry.body_id == body_id || body_slot(manager, entry.body_id) != BodySlot::Gone {
            return None;
        }
        entry.record = record;
        entry.body_id = body_id;
        entry.replaced = entry.replaced.wrapping_add(1);
        STATE.extra_replaced.bump();
    }
    if entry.record.is_null() {
        entry.record = record;
        entry.body_id = body_id;
        STATE.extra_registered.bump();
    }
    STATE.extra.set_at2(dock, role, entry);
    Some(2 + role as u32)
}
