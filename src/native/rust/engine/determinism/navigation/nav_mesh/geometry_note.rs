//! The bounds entry records each component's first geometry while the gather is in progress.
use x4::data::{component, geometry as fields, nav_mesh_gather as gather, std_string, vector};
use x4::{Address, image, os};

use super::types::{Geometry, NAME, OWNERS, PARTS};
use super::{c_api as c, children_count, snapshot_hash, x4_needs};

/// Only the thread currently gathering the watched vector can supply notes.
pub fn here() -> bool {
    c::watch_on.get() != 0 && c::watch_thread() != 0 && c::watch_thread() == os::thread_id()
}

/// Read begin and end in order. Ignore an incomplete trailing part.
fn span(list: Address) -> Option<(u64, u32)> {
    if list.is_null() {
        return None;
    }
    let begin = list.read::<u64>()?;
    let end = list.offset(vector::END).read::<u64>()?;
    let bytes = end.checked_sub(begin)?;
    Some((begin, (bytes / u64::from(gather::PART_SIZE)) as u32))
}

/// A failed count read records a start at zero.
pub fn count() -> u32 {
    span(c::watch_list()).map_or(0, |(_, n)| n)
}

/// Note the next owner, always returning zero so the shim continues to the native bounds call.
pub extern "C" fn bounds_note(object: Address) -> i32 {
    if here() && c::owner_count.get() < OWNERS as u32 {
        let index = c::owner_count.get() as usize;
        c::set_owner(index, object);
        c::set_start(index, count());
        c::set_link_diff(index, -2.0);
        c::owner_count.set(c::owner_count.get().wrapping_add(1));
    }
    0
}

/// Read a small-string name and sanitize its requested length even if the read was partial.
fn name(geometry: Address) -> [i8; NAME] {
    let mut bytes = [0u8; NAME];
    let Some(size) = geometry.offset(fields::NAME_SIZE).read::<u64>() else {
        return [0; NAME];
    };
    let Some(cap) = geometry.offset(fields::NAME_CAPACITY).read::<u64>() else {
        return [0; NAME];
    };
    let mut text = geometry.offset(fields::NAME);
    if cap > u64::from(std_string::proposed::INLINE_CAPACITY) {
        let mut address = text.value().to_ne_bytes();
        text.read_into(&mut address);
        text = Address::new(usize::from_ne_bytes(address));
    }
    let n = (size as usize).min(NAME - 1);
    if n == 0 || !text.read_into(&mut bytes[..n]) {
        bytes[0] = 0;
    }
    for byte in &mut bytes[..n] {
        if !byte.is_ascii_graphic() {
            *byte = b'_';
        }
    }
    bytes.map(|byte| byte as i8)
}

/// Resolve the component ID and vtable, then compare the cached and live children.
fn owner(row: &mut Geometry, index: usize) {
    let note = c::owner_at(index);
    let object = Address::new(note.component.value());
    if !object.is_null() {
        let mut id = [0; 8];
        object.offset(component::RUNTIME_ID.offset).read_into(&mut id);
        row.owner = u64::from_ne_bytes(id);
        if let Some(vtable) = object.read::<u64>() {
            row.owner_class = image::rva900_in(vtable, image::IMAGE_SPAN).unwrap_or(0);
        }
    }
    row.link_diff = note.link_diff;
    if !object.is_null() {
        row.children = children_count::cached(object);
        row.live_children = children_count::live(object).unwrap_or(u32::MAX);
    }
}

/// Copy the build identifiers and distinguish a missing part pose from a missing component link.
fn geometry(index: u32, count: u32, slot: usize, part: Address) -> Geometry {
    let mut row = Geometry {
        take: c::take.get(),
        id: c::build_id.get(),
        build_kind: c::build_kind.get() as u8,
        index,
        count,
        owner: 0,
        owner_class: 0,
        children: 0,
        live_children: 0,
        source: 0,
        pose_diff: -1.0,
        link_diff: -2.0,
        kind: 0,
        hash: snapshot_hash::BASIS,
        name: [0; NAME],
        pad: [0; 3],
    };
    if slot < c::owner_count.get() as usize {
        owner(&mut row, slot);
    }
    if (index as usize) < PARTS {
        let note = c::part_at(index as usize);
        if note.source != 0 {
            row.source = u32::from(note.source);
            row.pose_diff = note.diff;
        }
    }
    row.kind = u32::from(x4_needs::kind(part).read::<u8>().unwrap_or(0));
    let mut matrix = [0; 64];
    if x4_needs::transform(part).read_into(&mut matrix) {
        row.hash = snapshot_hash::transform(&matrix);
    }
    if let Some(ptr) = part.read::<Address>().filter(|p| !p.is_null()) {
        row.name = name(ptr);
    }
    row
}

/// Choose the last owner whose first part is no later than this entry.
pub fn record(list: Address) {
    if !c::has_geometries() {
        return;
    }
    let Some((begin, count)) = span(list) else {
        return;
    };
    let mut slot = 0;
    for i in 0..count {
        let offset = gather::PART_SIZE.wrapping_mul(i);
        let part = Address::new(begin.wrapping_add(u64::from(offset)) as usize);
        while slot + 1 < c::owner_count.get() as usize && c::owner_at(slot + 1).start <= i {
            slot += 1;
        }
        c::publish_geometry(geometry(i, count, slot, part));
    }
}
