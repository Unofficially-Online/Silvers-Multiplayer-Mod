//! The diagnostic MAP_FRESH_ROW of one place: how far the published poses of its moving objects are from the
//! simulated ones ('moved' objects have left the place in the simulation but not in the cache).
use core::sync::atomic::Ordering::SeqCst;

use x4::guard::{self, Filter};
use x4::{Address, Row, math};

use super::c_api;
use super::places_apply::resolve;
use super::state::STATE;
use super::types::OBJECTS_MAX;
use x4::data;

/// The gaps of one place's objects (mfresh_gap).
#[derive(Default)]
pub struct Gap {
    /// Objects with a movement controller seen.
    objects: u32,
    /// Of them, objects no longer under the place in the simulation.
    moved: u32,
    /// Objects more than 1 km from their simulated pose.
    far_off: u32,
    /// Faults (a non-finite distance, a caught exception).
    faults: u32,
    /// The largest distance (m).
    worst: f64,
    /// The sum of the distances (m).
    sum: f64,
    /// The runtime ID of the object with the largest distance.
    worst_id: u64,
}

/// What a row reports: the place's ID, whether it is here, and its gaps.
pub struct Measure {
    /// The place's runtime ID.
    id: u64,
    /// The place's object (NULL: not here).
    place: Address,
    /// The gaps.
    gap: Gap,
}

/// A 4x4 transform as X4 writes it (16 floats, 16-byte aligned like C's buffers).
#[repr(C, align(16))]
pub struct Transform(pub [f32; 16]);

/// The transform C starts both buffers from.
const IDENTITY: [f32; 16] = [0.0, 0.0, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0];

/// The children vector of `component`'s view bank `bank`: its first element's address and count; None when
/// unreadable or not a sane vector (mfresh_children).
fn children(component: Address, bank: u32) -> Option<(Address, usize)> {
    let at = component
        .offset(data::component::VIEW_CACHE)
        .offset(bank as usize * data::component::VIEW_CACHE_SIZE as usize)
        .offset(data::component_view_cache::proposed::CHILDREN);
    let mut bounds = [0usize; 2];
    if !at.read_slice(&mut bounds)
        || bounds[1] < bounds[0]
        || (bounds[1] - bounds[0]) % 8 != 0
        || (bounds[1] - bounds[0]) / 8 > 65536
    {
        return None;
    }
    Some((Address::new(bounds[0]), (bounds[1] - bounds[0]) / 8))
}

/// Measures one object of the place into `gap` (mfresh_gap_object).
fn gap_object(object: Address, place: Address, time: f64, gap: &mut Gap) {
    let Some(controller) = object.offset(data::positional::MOVEMENT_CONTROLLER).read::<Address>() else {
        return;
    };
    if controller.is_null() {
        return;
    }
    gap.objects += 1;
    let mut up = object;
    let mut under = false;
    let mut i = 0;
    while i < 32 && !up.is_null() && !under {
        up = up.offset(data::component::PARENT.offset).read::<Address>().unwrap_or(Address::NULL);
        under = up == place;
        i += 1;
    }
    if !under {
        gap.moved += 1;
        return;
    }
    let mut shown = Transform(IDENTITY);
    let mut live = Transform(IDENTITY);
    c_api::world_transform(object, &mut shown, place);
    c_api::transform_relative_to(object, &mut live, time, place);
    let x = f64::from(shown.0[0]) - f64::from(live.0[0]);
    let y = f64::from(shown.0[1]) - f64::from(live.0[1]);
    let z = f64::from(shown.0[2]) - f64::from(live.0[2]);
    let d = math::sqrt(x * x + y * y + z * z);
    if !math::isfinite(d) {
        gap.faults += 1;
        return;
    }
    gap.sum += d;
    if d > 1000.0 {
        gap.far_off += 1;
    }
    if d > gap.worst {
        gap.worst = d;
        if let Some(id) = object.offset(data::component::RUNTIME_ID.offset).read::<u64>() {
            gap.worst_id = id;
        }
    }
}

/// One zone of the place (or an object right under it): its objects measured while the row has room.
fn zone_measure(zone: Address, place: Address, bank: u32, time: f64, gap: &mut Gap) {
    if c_api::is_class(zone, c_api::MAP_TRUNCATION) != 0 {
        if gap.objects + gap.faults < OBJECTS_MAX {
            gap_object(zone, place, time, gap);
        }
        return;
    }
    let Some((objects, count)) = children(zone, bank) else {
        return;
    };
    let mut i = 0;
    while i < count && gap.objects + gap.faults < OBJECTS_MAX {
        let element = objects.offset(8 * i);
        let object = element.load_plain::<Address>();
        if !object.is_null() && c_api::is_class(object, c_api::MAP_TRUNCATION) != 0 {
            // C reads the element again after X4's class call (C10).
            gap_object(element.load_plain::<Address>(), place, time, gap);
        }
        i += 1;
    }
}

/// The place's gaps, or None when the row is refused (pins, no X4 thread block, no time, no bank): then the
/// caller's buffer stays untouched.
pub fn measure(id: u64) -> Option<Measure> {
    if STATE.row_pins.get() == 0 {
        let ok = x4::pin_ok(&data::component::proposed::function::GET_WORLD_TRANSFORM)
            && x4::pin_ok(&data::component::proposed::pin::TRANSFORM_RELATIVE_TO_WHOLE);
        STATE.row_pins.set(if ok { 1 } else { -1 });
    }
    let block = x4::tls::x4_block();
    let mut time = 0.0f64;
    let mut ready = 0u8;
    let mut bank = 0u32;
    let mut gap = Gap::default();
    if STATE.row_pins.get() < 0 {
        return None;
    }
    if block.is_null()
        || !block.offset(data::thread_state::INITIALIZED).read_slice(core::slice::from_mut(&mut ready))
        || ready == 0
        || !block.offset(data::thread_state::GAME_TIME).read_slice(core::slice::from_mut(&mut time))
        || !math::isfinite(time)
        || !x4::image::address(data::component::global::VIEW_CACHE_LATEST_INDEX.rva)
            .read_slice(core::slice::from_mut(&mut bank))
        || bank > 1
    {
        return None;
    }
    let mut place = Address::NULL;
    let walked = guard::catch(Filter::Any, || {
        place = resolve(id);
        if place.is_null() {
            return;
        }
        let Some((zones, zone_count)) = children(place, bank) else {
            return;
        };
        for z in 0..zone_count {
            let zone = zones.offset(8 * z).load_plain::<Address>();
            if !zone.is_null() {
                zone_measure(zone, place, bank, time, &mut gap);
            }
        }
    });
    if walked.is_err() {
        gap.faults += 1;
        STATE.faults.fetch_add(1, SeqCst);
    }
    Some(Measure { id, place, gap })
}

/// The row: place= here= objects= moved= over_1km= mean_m= worst_m= worst= faults=.
pub fn write(row: &mut Row, measure: &Measure) {
    let gap = &measure.gap;
    let placed = gap.objects.wrapping_sub(gap.moved);
    row.hex_u64_digits("place", measure.id, 10);
    row.int("here", i32::from(!measure.place.is_null()));
    row.uint("objects", gap.objects);
    row.uint("moved", gap.moved);
    row.uint("over_1km", gap.far_off);
    row.fixed("mean_m", if placed != 0 { gap.sum / f64::from(placed) } else { 0.0 }, 1);
    row.fixed("worst_m", gap.worst, 1);
    row.hex_u64("worst", gap.worst_id);
    row.uint("faults", gap.faults);
}
