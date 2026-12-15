//! Read an update's bodies and compound children using the same guarded snapshots as the gate.
use x4::c::refer_slice;
use x4::{Address, image};

use super::types::{Body, CHILD_RING, CHILDREN, Child, Identity, NONE, Step};
use super::x4_needs::{self as x, body, child, compound, motion, shape};
use super::{c_api as c, digests};

/// An unreadable link leaves a local identity, with record selector three.
pub fn identity(body: Address) -> Identity {
    let mut id = Identity { which: 3, klass: NONE as u8, ..Identity::default() };
    let Some(record) = x::link(body.offset(body::USER_DATA)) else { return id };
    let Some(component) = x::link(record) else { return id };
    if !x::copy(component.offset(x::RUNTIME), &mut id.runtime) {
        return id;
    }
    if let Some([main, second]) = x::read::<[Address; 2]>(component.offset(x::RECORDS)) {
        id.which = if record == main {
            0
        } else if record == second {
            1
        } else {
            2
        };
    }
    if id.runtime != 0 {
        let mut klass = NONE;
        id.key = c::world_key(id.runtime, &mut klass);
        id.klass = klass as u8;
    }
    id
}

/// Read the body header once and follow motion only when it has been allocated.
pub fn state(at: Address, out: &mut Body) -> bool {
    let mut head = [0u8; x::HEAD];
    if !x::copy(at, &mut head) {
        return false;
    }
    out.body_id = x::word(&head, body::ID);
    out.layer = u16::from_le_bytes(x::bytes(&head, body::OBJECT_LAYER));
    out.motion = head[body::MOTION_TYPE];
    out.flags = head[body::FLAGS];
    out.words[..3].copy_from_slice(&x::words::<3>(&head, body::POSITION));
    out.words[3..7].copy_from_slice(&x::words::<4>(&head, body::ROTATION));
    let properties = x::pointer(&head, body::MOTION_PROPERTIES);
    out.active = u32::MAX;
    out.words[7..].fill(0);
    if properties.is_null() {
        out.mass = 0;
        return true;
    }
    let mut data = [0u8; x::HEAD];
    if !x::copy(properties, &mut data) {
        return false;
    }
    out.words[7..10].copy_from_slice(&x::words::<3>(&data, motion::JOLT_MOTION_VELOCITY));
    out.words[10..].copy_from_slice(&x::words::<3>(&data, x::ANGULAR));
    out.active = x::word(&data, motion::JOLT_MOTION_ACTIVE_INDEX);
    let mut mass = [0; 5];
    for (i, word) in mass[..4].iter_mut().enumerate() {
        *word = x::long(&data, motion::INVERSE_INERTIA + i * size_of::<u64>());
    }
    mass[4] = u64::from(x::word(&data, motion::INVERSE_MASS));
    out.mass = digests::fold(0x5054_5241_434d_4153, &mass);
    true
}

/// At most eight decorators may precede the shape itself.
fn unwrap_shape(mut at: Address) -> Option<(Address, [u8; x::STRIDE])> {
    for _ in 0..=8 {
        let mut head = [0u8; x::STRIDE];
        if !x::copy(at, &mut head) {
            return None;
        }
        if u32::from(head[shape::TYPE]) != shape::TYPE_DECORATED {
            return Some((at, head));
        }
        at = x::pointer(&head, shape::DECORATED_INNER);
        if at.is_null() {
            return None;
        }
    }
    None
}

/// Relative class address, mapped back to the original build.
fn class(raw: &[u8]) -> u64 {
    image::rva900_of(x::pointer(raw, 0)) as u64
}

/// A child descriptor within the stored, bounded vector read.
fn descriptor(i: u32) -> &'static [u8] {
    let offset = i as usize * x::STRIDE;
    refer_slice(c::buffer().wrapping_add(offset), x::STRIDE)
}

/// Fold child classes, subtypes and poses in the original index order.
fn compound_hash(at: Address, mut hash: u64) -> Option<(u64, u32)> {
    let count: u32 = x::read(at.offset(compound::SUB_SHAPE_COUNT))?;
    let entries: Address = x::read(at.offset(compound::SUB_SHAPES))?;
    if count > CHILDREN
        || (count != 0
            && (entries.is_null() || c::created_read(entries, c::buffer(), count as usize * x::STRIDE) == 0))
    {
        return None;
    }
    for i in 0..count {
        let entry = descriptor(i);
        let child = x::pointer(entry, 0);
        let mut header = [0u8; shape::SUBTYPE.offset + 1];
        if child.is_null() || !x::copy(child, &mut header) {
            return None;
        }
        let tag = u64::from(i)
            | (u64::from(header[shape::TYPE]) << 32)
            | (u64::from(header[shape::SUBTYPE.offset]) << 40);
        let pose: [u64; 3] = core::array::from_fn(|j| x::long(entry, child::POSE + j * size_of::<u64>()));
        hash = digests::fold(hash, &[tag, class(&header)]);
        hash = digests::fold(hash, &pose);
    }
    Some((hash, count))
}

/// A missing shape succeeds with a zero digest. A bad link below it fails the trace.
pub fn geometry(b: &mut Body) -> Option<()> {
    b.children = 0;
    let Some(root) = x::link(b.body.offset(body::SHAPE)) else {
        b.shape = 0;
        return Some(());
    };
    let (at, head) = unwrap_shape(root)?;
    let kind = head[shape::TYPE];
    let tag = u64::from(kind) | (u64::from(head[shape::SUBTYPE.offset]) << 8);
    let hash = digests::fold(0x5054_5241_4353_4850, &[class(&head), tag]);
    if u32::from(kind) == shape::TYPE_COMPOUND {
        (b.shape, b.children) = compound_hash(at, hash)?;
    } else {
        b.shape = hash;
    }
    Some(())
}

/// The optional extended read can fail independently of the shorter digest read.
pub fn children(step: &Step, b: &Body) {
    for i in 0..b.children.min(CHILDREN) {
        let entry = descriptor(i);
        let at = x::pointer(entry, 0);
        let mut head = [0u8; x::CHILD_HEAD];
        let mut row = Child::default();
        if !at.is_null() && x::copy(at, &mut head) {
            row.klass = class(&head) as u32;
            row.kind = head[shape::TYPE];
            row.subtype = head[shape::SUBTYPE.offset];
            row.part = x::long(&head, x::PART);
            row.readable = 1;
        }
        row.tick = step.tick;
        row.step = step.step;
        row.scene = step.scene;
        row.id = b.id;
        row.index = i;
        row.count = b.children;
        row.pose = x::words(entry, child::POSE);
        row.user = x::word(entry, child::USER_DATA);
        let index = c::next_child().wrapping_sub(1) as u64;
        c::put_child(index % CHILD_RING, &row);
    }
}
