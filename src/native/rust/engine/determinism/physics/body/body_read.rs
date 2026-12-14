//! Reads body `which` of an object along X4's chain (record, scene, system, body manager, Jolt body) and writes it
//! as one BODY text. Every read is the probe's guarded sample read, in C's order.
use x4::Address;
use x4::data::{
    component, destructible, jolt_body, jolt_body_id, jolt_body_lock_interface, jolt_body_manager,
    jolt_compound_shape, jolt_decorated_shape, jolt_shape, physics_body, physics_body_record, physics_scene,
    physics_system, shape_holder,
};

use super::c_api::{sample_address, sample_bytes, sample_u32, sample_u64, sample_words8, sample_words32};
use super::text_write::Text;

/// Bodies an object holds (records at PHYSICS_RECORDS and the next word).
const BODIES_PER_OBJECT: u32 = 2;
/// Words of the pose read: position and rotation, four lanes each.
const POSE_WORDS: usize = 8;
/// Words of our window over the head of the motion properties (velocities, inertia, inverse mass, force).
const MOTION_WORDS: usize = 32;
/// Words of our window over the body's meta fields (group ids, friction, restitution, BodyID, layer bytes).
const META_WORDS: usize = 8;
/// Words of the record's velocity read (linear and angular, four lanes each) and of its delta read.
const VELOCITY_WORDS: usize = 8;
/// The meta word that holds the BodyID: process-local, so the text shows it as zero.
const META_ID_WORD: usize = (jolt_body::proposed::ID - jolt_body::proposed::META) / 4;
/// The shape bytes when they were not read (C's filler).
const UNREAD_SHAPE: [u8; 2] = [0xff, 0xff];

/// What the chain gave: everything the text prints except the shape.
struct Sample {
    /// The record's four flag bytes from its dynamic byte on.
    flags: u32,
    /// The shape holder's next refresh time as raw bits (0 without a holder).
    shape_due: u64,
    /// The Jolt BodyID.
    id: u32,
    /// The body's position and rotation.
    pose: [u32; POSE_WORDS],
    /// The head of the motion properties.
    motion: [u32; MOTION_WORDS],
    /// The record's last linear and angular velocity.
    velocities: [u32; VELOCITY_WORDS],
    /// The record's last velocity changes.
    deltas: [u32; VELOCITY_WORDS],
    /// The body's meta words.
    meta: [u32; META_WORDS],
    /// The Jolt body (for the shape reads after the text's head).
    body: Address,
}

/// The pointer at `at`, or None when the read fails.
fn pointer_at(at: Address) -> Option<Address> {
    let mut value = Address::NULL;
    sample_address(at, &mut value).then_some(value)
}

/// The u32 at `at`, or None when the read fails.
fn u32_at(at: Address) -> Option<u32> {
    let mut value = 0;
    sample_u32(at, &mut value).then_some(value)
}

/// The chain from the record to its Jolt body and every word the text prints, in C's read order; None when a read
/// fails or a link is not what X4 keeps there.
fn sample_chain(object: Address, record: Address) -> Option<Sample> {
    let owner = pointer_at(record.offset(physics_body_record::proposed::OWNER.offset))?;
    if owner != object {
        return None;
    }
    let wrapper = pointer_at(record.offset(physics_body_record::proposed::BODY))?;
    let id = u32_at(wrapper.offset(physics_body::proposed::ID))?;
    if id == jolt_body_id::proposed::INVALID {
        return None;
    }
    let scene = pointer_at(record.offset(physics_body_record::proposed::SCENE))?;
    let system = pointer_at(scene.offset(physics_scene::proposed::SYSTEM))?;
    let lock_interface = pointer_at(system.offset(physics_system::BODY_INTERFACE_NO_LOCK_LOCK_INTERFACE))?;
    let manager = pointer_at(lock_interface.offset(jolt_body_lock_interface::proposed::MANAGER))?;
    let mut count = 0u64;
    if !sample_u64(manager.offset(jolt_body_manager::BODIES_SIZE), &mut count) {
        return None;
    }
    let index = id & jolt_body_id::proposed::INDEX_MASK;
    if u64::from(index) >= count || count > u64::from(jolt_body_manager::proposed::MAX) {
        return None;
    }
    let bodies = pointer_at(manager.offset(jolt_body_manager::proposed::BODIES))?;
    let body = pointer_at(bodies.offset(index as usize * 8))?;
    if body.is_null() || body.value() & jolt_body_manager::proposed::FREE_SLOT_BIT as usize != 0 {
        return None;
    }
    if u32_at(body.offset(jolt_body::proposed::ID))? != id {
        return None;
    }
    if pointer_at(body.offset(jolt_body::proposed::USER_DATA))? != record {
        return None;
    }
    let motion_at = pointer_at(body.offset(jolt_body::proposed::MOTION_PROPERTIES))?;
    if motion_at.is_null() {
        return None;
    }
    let mut pose = [0u32; POSE_WORDS];
    let mut motion = [0u32; MOTION_WORDS];
    let mut meta = [0u32; META_WORDS];
    let mut velocities = [0u32; VELOCITY_WORDS];
    let mut deltas = [0u32; VELOCITY_WORDS];
    let read = sample_words8(body.offset(jolt_body::proposed::POSITION), &mut pose)
        && sample_words32(motion_at, &mut motion)
        && sample_words8(body.offset(jolt_body::proposed::META), &mut meta)
        && sample_words8(record.offset(physics_body_record::VELOCITIES), &mut velocities)
        && sample_words8(record.offset(physics_body_record::VELOCITY_DELTAS), &mut deltas);
    if !read {
        return None;
    }
    let flags = u32_at(record.offset(physics_body_record::proposed::DYNAMIC.offset))?;
    let holder = pointer_at(record.offset(physics_body_record::proposed::SHAPE_HOLDER))?;
    let mut shape_due = 0u64;
    if !holder.is_null() && !sample_u64(holder.offset(shape_holder::proposed::DUE_TIME), &mut shape_due) {
        return None;
    }
    Some(Sample { flags, shape_due, id, pose, motion, velocities, deltas, meta, body })
}

/// The shape's type and subtype bytes, the inner shape's of a decorated shape, and a compound inner shape's
/// sub-shape count (-1 when not read); every read may fail and leaves C's filler.
fn shape_of(body: Address) -> ([u8; 2], [u8; 2], i64) {
    let mut shape = Address::NULL;
    let mut inner = Address::NULL;
    let mut outer_type = UNREAD_SHAPE;
    let mut inner_type = UNREAD_SHAPE;
    if sample_address(body.offset(jolt_body::proposed::SHAPE), &mut shape) && !shape.is_null() {
        sample_bytes(shape.offset(jolt_shape::proposed::TYPE), &mut outer_type);
    }
    // A decorated shape wraps an inner shape.
    if !shape.is_null()
        && u32::from(outer_type[0]) == jolt_shape::proposed::TYPE_DECORATED
        && sample_address(shape.offset(jolt_decorated_shape::proposed::INNER), &mut inner)
        && !inner.is_null()
    {
        sample_bytes(inner.offset(jolt_shape::proposed::TYPE), &mut inner_type);
    }
    // A compound inner shape: its sub-shape count (the read may fill part of the word, as C's).
    let mut sub_shapes = u64::MAX;
    if !inner.is_null() && u32::from(inner_type[0]) == jolt_shape::proposed::TYPE_COMPOUND {
        sample_u64(inner.offset(jolt_compound_shape::proposed::SUB_SHAPE_COUNT), &mut sub_shapes);
    }
    (outer_type, inner_type, if sub_shapes == u64::MAX { -1 } else { sub_shapes as i64 })
}

/// Body `which` (0 or 1) of `object` as text into `out`: false when unreadable (out untouched), "none" when the
/// object has no body there. C faults on a NULL `out` when it writes; so does this.
pub fn body_state(object: Address, which: u32, out: Option<&mut [u8]>) -> bool {
    if which >= BODIES_PER_OBJECT {
        return false;
    }
    let Some(record) = pointer_at(object.offset(destructible::PHYSICS_RECORDS + which as usize * 8)) else {
        return false;
    };
    if record.is_null() {
        Text::new(out.expect("body_state out")).label("none");
        return true;
    }
    let Some(mut sample) = sample_chain(object, record) else { return false };
    sample.meta[META_ID_WORD] = 0;
    // The shape reads come after every chain read (C writes the text's head between them: a caller's buffer only).
    let (outer_type, inner_type, sub_shapes) = shape_of(sample.body);
    let mut text = Text::new(out.expect("body_state out"));
    text.label("flags=");
    text.hex(u64::from(sample.flags), 8);
    text.label(" shape_due=");
    text.hex(sample.shape_due, 16);
    text.label(" body_id=");
    text.hex(u64::from(sample.id), 8);
    text.label(" pose=");
    text.words(&sample.pose);
    text.label(" motion=");
    text.words(&sample.motion);
    text.label(" pre=");
    text.words(&sample.velocities);
    text.label(" delta=");
    text.words(&sample.deltas);
    text.label(" meta=");
    text.words(&sample.meta);
    text.label(" shape=");
    text.hex(u64::from(outer_type[0]), 2);
    text.hex(u64::from(outer_type[1]), 2);
    text.label("/");
    text.hex(u64::from(inner_type[0]), 2);
    text.hex(u64::from(inner_type[1]), 2);
    text.label(":");
    text.decimal(sub_shapes);
    true
}

/// The runtime ID field of an X4 object (for the Lua method's identity check).
pub fn runtime_id_at(object: Address) -> Option<u64> {
    object.offset(component::RUNTIME_ID.offset).read::<u64>()
}
