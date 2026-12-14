//! The census: the Jolt body manager behind a ship's physics record, and each of its dynamic bodies of X4's
//! defined-mass shape checked against Jolt's sphere fallback, bit for bit (C's body_mass_is_fallback,
//! body_mass_manager, body_mass_census, body_mass_census_text). Every read goes through the caller's reader.
use core::ffi::{c_int, c_void};

use x4::data::{
    jolt_body, jolt_body_manager, jolt_motion_properties, jolt_shape, physics_body_record, physics_scene,
};
use x4::mem::Plain;
use x4::{Address, Row};

use super::types::{Census, FALLBACK_WORDS, ReadFn};

/// Bodies a manager may list before the census refuses it.
const BODIES_MAX: u64 = 0x80_0000;
/// The interface's manager pointer (C's iface + 8).
const IFACE_MANAGER: usize = 8;
/// Jolt's EMotionType::Dynamic.
const MOTION_DYNAMIC: u8 = 2;
/// The outer shape X4 gives a body of defined mass: (type, subtype).
const OUTER_SHAPE: [u8; 2] = [2, 0x11];
/// The decorated inner shape: (type, subtype).
const INNER_SHAPE: [u8; 2] = [1, 8];
/// The rotation word of the identity (1.0f's bits).
const ONE_BITS: u32 = 0x3f80_0000;

/// The value of `T` at `at` through `read`; None when it fails (C's `read(at, &value, sizeof value)`).
fn read_at<T: Plain>(read: ReadFn, at: Address, mut value: T) -> Option<T> {
    let dest = (&mut value as *mut T).cast::<c_void>();
    (read(at.as_c().cast_const().cast(), dest, size_of::<T>()) != 0).then_some(value)
}

/// A pointer at `at` through `read`; None when the read fails or it is NULL.
fn pointer_at(read: ReadFn, at: Address) -> Option<Address> {
    read_at(read, at, Address::NULL).filter(|p| !p.is_null())
}

/// 1 when the inverse-inertia and rotation words are the fallback for that inverse mass: 2.5 times it on the
/// diagonal, the identity rotation.
pub fn is_fallback(words: &[u32; FALLBACK_WORDS], inv_mass_bits: u32) -> bool {
    let lane = (2.5f32 * f32::from_bits(inv_mass_bits)).to_bits();
    words[..4].iter().all(|&w| w == lane) && words[4..7].iter().all(|&w| w == 0) && words[7] == ONE_BITS
}

/// The body manager behind `object`'s physics record (by body_state's path; the interface's offset differs
/// per gate); None when a read fails or the record is another object's.
pub fn manager(read: ReadFn, object: Address, record: Address, iface_offset: u32) -> Option<Address> {
    if record.is_null() || read_at(read, record, Address::NULL)? != object {
        return None;
    }
    let scene = pointer_at(read, record.offset(physics_body_record::proposed::SCENE))?;
    let system = pointer_at(read, scene.offset(physics_scene::proposed::SYSTEM))?;
    let iface = pointer_at(read, system.offset(iface_offset as usize))?;
    read_at(read, iface.offset(IFACE_MANAGER), Address::NULL)
}

/// What one body adds to the census.
enum Seen {
    /// Not a body (a free slot) or not counted further.
    Skip,
    /// A body whose words could not be read.
    Unreadable,
}

/// One body of the manager's array counted into `c` (the C loop's body).
fn body_count(read: ReadFn, body: Address, c: &mut Census) -> Result<(), Seen> {
    let kind = read_at(read, body.offset(jolt_body::proposed::MOTION_TYPE), 0u8).ok_or(Seen::Unreadable)?;
    if kind != MOTION_DYNAMIC {
        return Err(Seen::Skip);
    }
    c.dynamic += 1;
    let shape = pointer_at(read, body.offset(jolt_body::proposed::SHAPE)).ok_or(Seen::Unreadable)?;
    let outer = read_at(read, shape.offset(jolt_shape::proposed::TYPE), [0u8; 2]).ok_or(Seen::Unreadable)?;
    if outer != OUTER_SHAPE {
        return Err(Seen::Skip);
    }
    let inner =
        pointer_at(read, shape.offset(jolt_shape::proposed::DECORATED_INNER)).ok_or(Seen::Unreadable)?;
    let kinds = read_at(read, inner.offset(jolt_shape::proposed::TYPE), [0u8; 2]).ok_or(Seen::Unreadable)?;
    if kinds != INNER_SHAPE {
        return Err(Seen::Skip);
    }
    let record = pointer_at(read, body.offset(jolt_body::proposed::USER_DATA)).ok_or(Seen::Unreadable)?;
    let fixed = read_at(read, record.offset(physics_body_record::NO_FEEDBACK.offset), 0u8);
    if fixed.ok_or(Seen::Unreadable)? != 1 {
        c.updated += 1;
        return Err(Seen::Skip);
    }
    let motion =
        pointer_at(read, body.offset(jolt_body::proposed::MOTION_PROPERTIES)).ok_or(Seen::Unreadable)?;
    let inertia = motion.offset(jolt_motion_properties::proposed::INVERSE_INERTIA);
    let words = read_at(read, inertia, [0u32; FALLBACK_WORDS]).ok_or(Seen::Unreadable)?;
    let mass = motion.offset(jolt_motion_properties::proposed::INVERSE_MASS);
    let inv_mass = read_at(read, mass, 0u32).ok_or(Seen::Unreadable)?;
    c.seen += 1;
    if is_fallback(&words, inv_mass) {
        c.fallback += 1;
    } else {
        c.differ += 1;
    }
    Ok(())
}

/// Count the manager's bodies into `c` (zeroed first); false when the manager or its array is unreadable. A
/// free slot of the array holds an odd value.
pub fn census(read: ReadFn, manager: Address, c: &mut Census) -> bool {
    *c = Census::default();
    if manager.is_null() {
        return false;
    }
    let Some(count) = read_at(read, manager.offset(jolt_body_manager::BODIES_SIZE), 0u64) else {
        return false;
    };
    if count > BODIES_MAX {
        return false;
    }
    let array = manager.offset(jolt_body_manager::proposed::BODIES);
    let Some(bodies) = read_at(read, array, Address::NULL) else {
        return false;
    };
    if count != 0 && bodies.is_null() {
        return false;
    }
    for i in 0..count as usize {
        let Some(body) = read_at(read, bodies.offset(i * 8), Address::NULL) else {
            c.unreadable += 1;
            continue;
        };
        if body.is_null() || body.value() & 1 != 0 {
            continue;
        }
        c.bodies += 1;
        if let Err(Seen::Unreadable) = body_count(read, body, c) {
            c.unreadable += 1;
        }
    }
    true
}

/// The census as the row's text (C's status_length).
pub fn census_text(c: &Census, row: &mut Row<'_>) -> c_int {
    row.u64("bodies", c.bodies)
        .u64("dynamic", c.dynamic)
        .u64("seen", c.seen)
        .u64("fallback", c.fallback)
        .u64("differ", c.differ)
        .u64("updated", c.updated)
        .u64("unreadable", c.unreadable);
    row.length()
}
