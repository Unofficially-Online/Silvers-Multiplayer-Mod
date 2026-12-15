//! What a STEER record carries of a steering model and its behaviours: the steering model's step state and
//! each behaviour's constructor fields (x4 facts; C's tables join_steer_ranges and join_steer_classes), and
//! the counts the shape check derives from them (C's join_steer_bytes, join_steer_class_of).
use x4::data::{
    chase_behaviour, crazy_ivan_behaviour, dogfight_behaviour1, dogfight_behaviour2,
    evasive_random_steering_behaviour, evasive_simple_steering_behaviour, evasive_spiral_steering_behaviour,
    frontal_capital_combat_steering_behaviour, gain_distance_behaviour, generic_steering_behaviour,
    mining_behaviour, parallel_path_steering_behaviour, spiral_behaviour, steering_flight_control_model,
};
use x4::facts::Global;

use super::records::{SteerClass, SteerRange};

/// STEERPT's points: ROUTE point records with list 2 (C's JOIN_STEER_LIST).
pub const STEER_LIST: u16 = 2;
/// The model's carried ranges (C's JOIN_STEER_NRANGES).
pub const STEER_NRANGES: usize = 14;
/// The behaviour classes this build knows (C's JOIN_STEER_NCLASSES).
pub const STEER_NCLASSES: usize = 13;

/// join_steer_bytes: the carried bytes of these ranges (a vector range carries 12 of each 16).
pub fn steer_bytes(ranges: &[SteerRange]) -> u32 {
    ranges
        .iter()
        .map(|r| if r.vectors != 0 { u32::from(r.len) / 16 * 12 } else { u32::from(r.len) })
        .fold(0u32, u32::wrapping_add)
}

/// The most ranges a behaviour carries (C's join_steer_class.r).
const CLASS_RANGES: usize = 5;
/// No range.
const NO_RANGE: SteerRange = SteerRange { at: 0, len: 0, vectors: 0 };

/// A facts row {offset, size, vectors} as a carried range.
const fn range(row: (u32, u32, u8)) -> SteerRange {
    SteerRange { at: row.0 as u16, len: row.1 as u16, vectors: row.2 }
}

/// A behaviour class: its vtable and the fields its constructor writes.
const fn class(vtable: Global, rows: &[(u32, u32, u8)]) -> SteerClass {
    let mut r = [NO_RANGE; CLASS_RANGES];
    let mut i = 0;
    while i < rows.len() {
        r[i] = range(rows[i]);
        i += 1;
    }
    SteerClass { vtable: vtable.rva, n: rows.len() as u32, r }
}

/// The model's carried ranges (C's join_steer_ranges): the steering step's state.
const RANGES: [SteerRange; STEER_NRANGES] = {
    let rows = steering_flight_control_model::proposed::STEP_STATE;
    let mut out = [NO_RANGE; STEER_NRANGES];
    let mut i = 0;
    while i < STEER_NRANGES {
        out[i] = range(rows[i]);
        i += 1;
    }
    out
};

/// The behaviour classes and the fields each one's constructor writes (C's join_steer_classes, in its order).
const CLASSES: [SteerClass; STEER_NCLASSES] = [
    class(
        generic_steering_behaviour::global::VTABLE,
        &generic_steering_behaviour::proposed::CONSTRUCTOR_FIELDS,
    ),
    class(dogfight_behaviour1::global::VTABLE, &dogfight_behaviour1::proposed::CONSTRUCTOR_FIELDS),
    class(chase_behaviour::global::VTABLE, &chase_behaviour::proposed::CONSTRUCTOR_FIELDS),
    class(gain_distance_behaviour::global::VTABLE, &gain_distance_behaviour::proposed::CONSTRUCTOR_FIELDS),
    class(
        evasive_simple_steering_behaviour::global::VTABLE,
        &evasive_simple_steering_behaviour::proposed::CONSTRUCTOR_FIELDS,
    ),
    class(spiral_behaviour::global::VTABLE, &spiral_behaviour::proposed::CONSTRUCTOR_FIELDS),
    class(dogfight_behaviour2::global::VTABLE, &dogfight_behaviour2::proposed::CONSTRUCTOR_FIELDS),
    class(crazy_ivan_behaviour::global::VTABLE, &crazy_ivan_behaviour::proposed::CONSTRUCTOR_FIELDS),
    class(
        evasive_random_steering_behaviour::global::VTABLE,
        &evasive_random_steering_behaviour::proposed::CONSTRUCTOR_FIELDS,
    ),
    class(
        evasive_spiral_steering_behaviour::global::VTABLE,
        &evasive_spiral_steering_behaviour::proposed::CONSTRUCTOR_FIELDS,
    ),
    class(
        parallel_path_steering_behaviour::global::VTABLE,
        &parallel_path_steering_behaviour::proposed::CONSTRUCTOR_FIELDS,
    ),
    class(
        frontal_capital_combat_steering_behaviour::global::VTABLE,
        &frontal_capital_combat_steering_behaviour::proposed::CONSTRUCTOR_FIELDS,
    ),
    class(mining_behaviour::global::VTABLE, &mining_behaviour::proposed::CONSTRUCTOR_FIELDS),
];

/// The model's carried ranges (C's join_steer_ranges).
pub fn steer_ranges() -> &'static [SteerRange] {
    &RANGES
}

/// The model's carried bytes: join_steer_bytes(join_steer_ranges, JOIN_STEER_NRANGES).
pub fn steer_model_bytes() -> u32 {
    steer_bytes(steer_ranges())
}

/// Find the first matching vtable in the build's behaviour class table.
pub fn class_index(vtable: u32) -> Option<usize> {
    CLASSES.iter().position(|c| c.vtable == vtable)
}

/// Return the class description used to capture, validate and restore this behaviour.
pub fn steer_class_of(vtable: u32) -> Option<SteerClass> {
    let i = class_index(vtable)?;
    Some(CLASSES[i])
}
