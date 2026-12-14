//! HEALTH, POSE and SHIELD reads of the census (session/join/join_world/health.h): a destructible's shield group,
//! a movement controller's pose form and lanes, a shield group's other fields, and the records' order. Every X4
//! read goes through the join's reader (C's join_read, which tests replace); a value C reads into a caller's
//! variable is read there in place, so a failed read leaves it as C's does.
use x4::Address;
use x4::c::*;
use x4::image::{self, IMAGE_SPAN};
use x4::mem::Plain;

use super::c_api;
use super::records::{HealthRecord, PoseRecord, SHIELD_MODS_PRESENT, ShieldRecord};
use super::shapes_flight::{DOCK_VTABLE, UNDOCK_VTABLE};

/// The shield group pointer in a destructible (C's JOIN_SHIELD_GROUP).
pub const SHIELD_GROUP: usize = 0x290;
/// The group's shields: begin and end of a vector of pointers (C's JOIN_SHIELD_BEGIN).
pub const SHIELD_BEGIN: usize = 0x10;
/// The recharge rate, a float (C's JOIN_SHIELD_RATE).
pub const SHIELD_RATE: usize = 0x28;
/// The maximum, a double (C's JOIN_SHIELD_MAX).
pub const SHIELD_MAX: usize = 0x40;
/// The recharge delay, a double (C's JOIN_SHIELD_DELAY).
pub const SHIELD_DELAY: usize = 0x48;
/// The recharge factor, a float (C's JOIN_SHIELD_FACTOR).
pub const SHIELD_FACTOR: usize = 0x50;
/// The value, a double (C's JOIN_SHIELD_VALUE).
pub const SHIELD_VALUE: usize = 0x68;
/// The changed time, a double (C's JOIN_SHIELD_CHANGED).
pub const SHIELD_CHANGED: usize = 0x70;
/// The group's ShieldRechargeSource: its vtable, then the group (C's JOIN_SHIELD_SOURCE).
pub const SHIELD_SOURCE: usize = 0x90;
/// The modifiers pointer (C's JOIN_SHIELD_MODS).
pub const SHIELD_MODS: usize = 0xa0;
/// The modifiers' three float factors (C's JOIN_SHIELD_MOD_FACTORS).
pub const SHIELD_MOD_FACTORS: usize = 0x18;
/// The most shields a group may hold for the census.
const SHIELD_COUNT_MAX: usize = 4096;
/// U::ShieldRechargeSource's vtable (C's JOIN_SHIELD_SOURCE_VT).
pub const SHIELD_SOURCE_VT: u32 = x4::data::shield_recharge_source::global::VTABLE.rva;
/// U::NavigationController's vtable (C's JOIN_NAV_VTABLE).
pub const NAV_VTABLE: u32 = x4::data::navigation_controller::global::VTABLE.rva;
/// Pose form 1's getter: four vectors at controller+0x10 (C's JOIN_POSE_GETTER_10).
pub const POSE_GETTER_10: u32 =
    x4::data::movement_controller::proposed::pin::TRANSFORM_CONTROLLER_POSE_AT_10.rva;
/// Pose form 2's getter: four vectors at controller+0x20 (C's JOIN_POSE_GETTER_20).
pub const POSE_GETTER_20: u32 =
    x4::data::movement_controller::proposed::function::POSE_CONSTANT_STORED_TRANSFORM.rva;
/// U::LinearAccelerationController's getter: form 3 (C's JOIN_POSE_GETTER_LINEAR).
pub const POSE_GETTER_LINEAR: u32 = x4::data::linear_acceleration_controller::proposed::function::POSE.rva;
/// U::LinearVelocityController's getter: form 3 (C's JOIN_POSE_GETTER_LINEARV).
pub const POSE_GETTER_LINEARV: u32 = x4::data::linear_velocity_controller::proposed::function::POSE.rva;
/// U::LinearDecelerationController's getter: form 3 (C's JOIN_POSE_GETTER_LINEARD).
pub const POSE_GETTER_LINEARD: u32 =
    x4::data::linear_deceleration_controller::proposed::pin::POSE_AT_TIME_DECELERATING.rva;
/// U::TargetSpeedController's getter: form 3 (C's JOIN_POSE_GETTER_TSPEED).
pub const POSE_GETTER_TSPEED: u32 = x4::data::target_speed_controller::proposed::function::POSE.rva;
/// The getter's slot in a controller's vtable.
const POSE_GETTER_SLOT: usize = 0x30;
/// C tests a vtable against the image's end as the literal 0x6fa9000.
const _: () = assert!(IMAGE_SPAN == 0x6fa_9000);

/// What join_shield_read found besides its answer.
pub struct ShieldRead<'a> {
    /// The group (C's *group), NULL when it has none.
    pub group: &'a mut Address,
    /// The value's bits (C's *value).
    pub value: &'a mut u64,
    /// The changed time's bits (C's *changed).
    pub changed: &'a mut u64,
    /// The maximum's bits (C's *maximum).
    pub maximum: &'a mut u64,
    /// The shield count (C's *count).
    pub count: &'a mut u32,
    /// A complete recharge read in canonical form (C's *full).
    pub full: &'a mut c_int,
}

/// C's `join_read(at, out, sizeof *out)` into a caller's value: a failed read may leave it partly written, as C's.
pub fn read_in_place<T: Plain>(reader: Reader, at: Address, out: &mut T) -> bool {
    reader.read_into(at, slice_mut((out as *mut T).cast::<u8>(), size_of::<T>()))
}

/// An object's shield group checked as shield_state does (C's join_shield_read); with `now` a full recharge reads
/// value = maximum, changed = 0 and sets `full`. False: no ShieldRechargeSource's group, or unreadable fields.
pub fn shield_read(object: Address, mut out: ShieldRead<'_>, now: Option<f64>) -> bool {
    let reader = c_api::reader();
    *out.group = Address::NULL;
    *out.value = 0;
    *out.changed = 0;
    *out.maximum = 0;
    *out.count = 0;
    *out.full = 0;
    let Some(group) = reader.read::<Address>(object.offset(SHIELD_GROUP)) else {
        return false;
    };
    if group.is_null() {
        return true;
    }
    let Some(fields) = shield_fields(reader, group, &mut out) else {
        return false;
    };
    *out.count = fields.count;
    *out.group = group;
    if let Some(now) = now {
        let full = c_api::shield_full_at(
            f64::from_bits(*out.value),
            f64::from_bits(*out.changed),
            f64::from_bits(*out.maximum),
            f64::from_bits(fields.delay),
            f32::from_bits(fields.rate),
            f32::from_bits(fields.factor),
            u64::from(fields.count),
            &fields.mods,
            now,
        );
        if let Some(full) = full {
            *out.value = full.to_bits();
            *out.changed = 0;
            *out.full = 1;
        }
    }
    true
}

/// A group's fields that stay inside shield_read.
struct ShieldFields {
    /// The shield count.
    count: u32,
    /// The recharge delay's bits.
    delay: u64,
    /// The recharge rate's bits.
    rate: u32,
    /// The recharge factor's bits.
    factor: u32,
    /// The modifiers' three factors (1.0 each without modifiers).
    mods: [f32; 3],
}

/// The group's checks and reads in C's order; value, changed and maximum straight into the caller's values.
fn shield_fields(reader: Reader, group: Address, out: &mut ShieldRead<'_>) -> Option<ShieldFields> {
    let source_vt = reader.read::<usize>(group.offset(SHIELD_SOURCE))?;
    if source_vt != image::p(SHIELD_SOURCE_VT) as usize {
        return None;
    }
    let source_group = reader.read::<Address>(group.offset(SHIELD_SOURCE + 8))?;
    if source_group != group {
        return None;
    }
    let begin = reader.read::<usize>(group.offset(SHIELD_BEGIN))?;
    let end = reader.read::<usize>(group.offset(SHIELD_BEGIN + 8))?;
    if end < begin || (end - begin) % 8 != 0 || (end - begin) / 8 > SHIELD_COUNT_MAX {
        return None;
    }
    let read_all = read_in_place(reader, group.offset(SHIELD_VALUE), out.value)
        && read_in_place(reader, group.offset(SHIELD_CHANGED), out.changed)
        && read_in_place(reader, group.offset(SHIELD_MAX), out.maximum);
    if !read_all {
        return None;
    }
    let delay = reader.read::<u64>(group.offset(SHIELD_DELAY))?;
    let rate = reader.read::<u32>(group.offset(SHIELD_RATE))?;
    let factor = reader.read::<u32>(group.offset(SHIELD_FACTOR))?;
    let modifiers = reader.read::<Address>(group.offset(SHIELD_MODS))?;
    let mut mods = [1.0f32.to_bits(); 3];
    if !modifiers.is_null() {
        mods = reader.read::<[u32; 3]>(modifiers.offset(SHIELD_MOD_FACTORS))?;
    }
    let count = u32::try_from((end - begin) / 8).expect("at most SHIELD_COUNT_MAX");
    Some(ShieldFields { count, delay, rate, factor, mods: mods.map(f32::from_bits) })
}

// Forms: -1 unreadable; 1 and 2 the two transform getters; 3 the linear controllers' start transform (not hashed by
// the census); 0 none (navigation, dock, unknown, stop-and-align and towing controllers).
/// A controller's pose form as the census reads it, its vtable's RVA into `kind` (C's join_pose_form).
pub fn pose_form(controller: Address, kind: &mut u32) -> c_int {
    let reader = c_api::reader();
    *kind = 0;
    let Some(vtable) = reader.read::<usize>(controller) else {
        return -1;
    };
    let vtable = c_api::canonical_vtable(vtable);
    if vtable < image::base() as usize || vtable >= image::p(IMAGE_SPAN) as usize {
        return -1;
    }
    // C's (uint32_t)X4R(vtable): the 9.00 RVA cut to 32 bits.
    *kind = image::rva900_of(Address::new(vtable)) as u32;
    if *kind == NAV_VTABLE || *kind == DOCK_VTABLE || *kind == UNDOCK_VTABLE {
        return 0;
    }
    let Some(getter) = reader.read::<usize>(Address::new(vtable).offset(POSE_GETTER_SLOT)) else {
        return -1;
    };
    let is = |rva: u32| getter == image::p(rva) as usize;
    if is(POSE_GETTER_10) {
        1
    } else if is(POSE_GETTER_20) {
        2
    } else if is(POSE_GETTER_LINEAR)
        || is(POSE_GETTER_LINEARV)
        || is(POSE_GETTER_LINEARD)
        || is(POSE_GETTER_TSPEED)
    {
        3
    } else {
        0
    }
}

/// Form 3: is the joiner's start transform the session's but for the save's rounding (C's join_pose_near)?
pub fn pose_near(mine: &[u32], theirs: &[u32]) -> bool {
    mine.iter().zip(theirs).take(12).all(|(&a, &b)| {
        let (a, b) = (f32::from_bits(a), f32::from_bits(b));
        (a - b).abs() <= 1e-4f32 + 1e-6f32 * b.abs()
    })
}

/// The pose lanes of form 1 (at controller+0x10) or any other (at +0x20): four vectors' x, y, z into `xyz`, which
/// a failed read leaves as it was (C's join_pose_lanes).
pub fn pose_lanes(controller: Address, form: u32, xyz: &mut [u32]) -> bool {
    let at = if form == 1 { 0x10 } else { 0x20 };
    let Some(words) = c_api::reader().read::<[u32; 16]>(controller.offset(at)) else {
        return false;
    };
    for (lane, vector) in xyz.chunks_exact_mut(3).zip(words.chunks_exact(4)) {
        lane.copy_from_slice(&vector[..3]);
    }
    true
}

/// A shield group's census fields beyond value and changed time into `r` (C's join_shield_params): delay, rate,
/// factor and the modifiers' three factors (1.0 each without modifiers). False: unreadable (`r` partly written).
pub fn shield_params(group: Address, r: &mut ShieldRecord) -> bool {
    let reader = c_api::reader();
    r.mods = [1.0f32.to_bits(); 3];
    r.flags = 0;
    let read_all = read_in_place(reader, group.offset(SHIELD_DELAY), &mut r.delay)
        && read_in_place(reader, group.offset(SHIELD_RATE), &mut r.rate)
        && read_in_place(reader, group.offset(SHIELD_FACTOR), &mut r.factor);
    if !read_all {
        return false;
    }
    let mut modifiers = Address::NULL;
    if !read_in_place(reader, group.offset(SHIELD_MODS), &mut modifiers) {
        return false;
    }
    if !modifiers.is_null() {
        if !read_in_place(reader, modifiers.offset(SHIELD_MOD_FACTORS), &mut r.mods) {
            return false;
        }
        r.flags |= SHIELD_MODS_PRESENT;
    }
    true
}

/// HEALTH records' order: by portable key (C's join_health_cmp).
pub fn health_order(a: &HealthRecord, b: &HealthRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}

/// POSE records' order: by portable key (C's join_pose_cmp).
pub fn pose_order(a: &PoseRecord, b: &PoseRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}
