//! Supply simulation poses only to a gather running on the join thread.
use x4::c::Opaque;
use x4::{Address, os};

use super::types::{BANK, OWN, PARTS};
use super::{c_api as c, geometry_note, x4_needs};

/// The transform callbacks take a 16-byte-aligned stack buffer.
#[repr(C, align(16))]
pub struct Pose(pub [f32; 16]);

/// Check the handover marker before reading the current thread ID.
fn here() -> bool {
    c::pose_sim.get() != 0 && c::gather_thread() != 0 && c::gather_thread() == os::thread_id()
}

/// Preserve the native comparison for unordered differences, including after a NaN.
fn difference(stock: &[f32; 16], actual: [f32; 16]) -> f32 {
    let mut largest = 0.0;
    for (&a, b) in stock.iter().zip(actual) {
        let delta = (a - b).abs();
        if delta <= largest {
            continue;
        }
        largest = delta;
    }
    largest
}

/// Compare the stock result on an aligned copy. The simulation call writes the caller's own output.
pub fn hierarchy(component: Opaque, out: Address, space: Opaque, flag: u64) -> Opaque {
    let watch = geometry_note::here();
    if !here() || flag & 0xff != 0 || out.is_null() {
        let result = c::hierarchy(component, out, space, flag);
        if watch && c::owner_count.get() != 0 {
            c::set_link_diff(c::owner_count.get() as usize - 1, -1.0);
        }
        return result;
    }
    let mut stock = Pose([0.0; 16]);
    if watch {
        stock.0 = out.load_plain();
        c::stock_transform(component, &mut stock, space, flag);
    }
    c::simulation_transform(component, out, c::game_time.get(), space);
    c::pose_links.set(c::pose_links.get().wrapping_add(1));
    if watch && c::owner_count.get() != 0 {
        let last = c::owner_count.get() as usize - 1;
        c::set_link_diff(last, difference(&stock.0, out.load_plain()));
    }
    Opaque::of_value(out.value())
}

/// Read the watched part's stock pose again for comparison only after identifying its source.
fn note(index: usize, part: Address, stock: Address, actual: Option<Address>) {
    let source = if stock == x4_needs::own_pose(part) { OWN } else { BANK };
    c::set_source(index, source);
    let delta = match actual {
        Some(value) if !stock.is_null() => difference(&stock.load_plain(), value.load_plain()),
        _ => -1.0,
    };
    c::set_part_diff(index, delta);
}

/// The native node returns translation first. Publish the three axes before translation for the gather.
pub fn part(component: Opaque, part: Address) -> Address {
    let index = geometry_note::here().then(geometry_note::count).filter(|&i| (i as usize) < PARTS);
    if !here() {
        let result = c::stock_part(component, part);
        if let Some(i) = index {
            note(i as usize, part, result, None);
        }
        return result;
    }
    let mut node = Pose([0.0; 16]);
    if !c::node_pose(component, &mut node, part, c::game_time.get()) {
        c::pose_failed.set(c::pose_failed.get().wrapping_add(1));
        return c::stock_part(component, part);
    }
    let answer = c::pose_output();
    answer.store_plain::<[f32; 12]>(node.0[4..].try_into().expect("three pose axes"));
    let translation: [f32; 4] = node.0[..4].try_into().expect("translation");
    answer.offset(size_of::<[f32; 12]>()).store_plain(translation);
    c::pose_parts.set(c::pose_parts.get().wrapping_add(1));
    if let Some(i) = index {
        note(i as usize, part, c::stock_part(component, part), Some(answer));
    }
    answer
}
