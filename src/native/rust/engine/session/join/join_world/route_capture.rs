//! ROUTE's, PARAM's and DOCK's savers and reads (session/join/join_world/flight_2.h): an Agent's applied and
//! pending waypoints as ROUTE records, its three flight parameter slots as a PARAM record, a dock or undock
//! controller's census fields as a DOCK record, and their orders. Every X4 read goes through the join's reader;
//! what C reads into a caller's buffer or record is read there in place, so a failed read leaves it as C's.
//! The tables the admission also reads (the Agent's ROUTE ID and byte offsets, the PARAM role names) and the
//! points' scratch buffer stay C, reached by import.
use x4::Address;
use x4::c::*;
use x4::image;

use super::c_api::{self, Tables};
use super::flight_read::{self, AGENT_PENDING, AGENT_WAYPOINT, AGENT_WAYPOINTS};
use super::health_read::read_in_place;
use super::records::*;
use super::shapes_flight::{DOCK_VTABLE, UNDOCK_VTABLE};

/// A FlightPoint's vtable, the entries of an Agent's waypoint vectors (C's JOIN_ROUTE_POINT_VT).
pub const ROUTE_POINT_VT: u32 = x4::data::flight_point::global::VTABLE.rva;
/// A NavPoint's vtable, a FlightPoint's sub-point (C's JOIN_ROUTE_NAV_VT).
pub const ROUTE_NAV_VT: u32 = x4::data::nav_point::global::VTABLE.rva;
/// A FlightPoint's owned sub-point (C's JOIN_ROUTE_SUBPOINT).
pub const ROUTE_SUBPOINT: usize = x4::data::flight_point::SUB_POINT;
/// A sub-point's bytes (C's JOIN_ROUTE_SUBSIZE).
pub const ROUTE_SUBSIZE: usize = 0x60;
/// The Agent's word read with the six ROUTE bytes (C's JOIN_ROUTE_F70).
pub const ROUTE_F70: usize = 0xf70;
/// The Agent's forced navigation reference, distinct from the active one at +0xf48; a step can choose it even
/// with no new waypoint (C's JOIN_AGENT_FORCED_REF).
pub const AGENT_FORCED_REF: usize = 0xf50;
/// A waypoint's or sub-point's reference runtime ID.
const POINT_ID: usize = 0x10;
/// A waypoint's or sub-point's connection.
const POINT_CONNECTION: usize = x4::data::flight_point::CONNECTION;
/// The Agent's ROUTE IDs and bytes (C's join_route_ids_at / join_route_bytes_at: C tables, admit/route.h too).
const ROUTE_IDS: usize = 4;
/// The Agent's carried ROUTE bytes (join_route_bytes_at's length).
const ROUTE_BYTES: usize = 6;

/// The read and write slots, one stride per selector (C's JOIN_PARAM_STRIDE).
pub const PARAM_STRIDE: u32 = 0x1a0;
/// The Agent's own copy, the third slot (C's JOIN_PARAM_OWN).
pub const PARAM_OWN: u32 = 0x340;
/// What the engine's slot copy copies (C's JOIN_PARAM_SPAN).
pub const PARAM_SPAN: usize = 0x19c;
/// The flight parameter object (C's JOIN_PARAM_OBJECT).
pub const PARAM_OBJECT: usize = 0x140;
/// A slot's vector (C's JOIN_PARAM_VECTOR).
pub const PARAM_VECTOR: usize = 0x160;
/// A slot's runtime ID (C's JOIN_PARAM_ID).
pub const PARAM_ID: usize = 0x170;
/// A slot's time (C's JOIN_PARAM_TIME).
pub const PARAM_TIME: usize = 0x178;
/// A slot's tail and its bytes (C's JOIN_PARAM_TAIL / JOIN_PARAM_TAIL_LEN).
pub const PARAM_TAIL: usize = 0x180;
/// The tail's bytes (C's JOIN_PARAM_TAIL_LEN).
pub const PARAM_TAIL_LEN: usize = 0x1c;
/// The pathing read selector X4 flips each frame (C's JOIN_PARAM_READ_INDEX).
pub const PARAM_READ_INDEX: u32 = x4::data::pathing_manager::global::STATE_BUFFER_INDEX_READ.rva;
/// The pathing write selector (C's JOIN_PARAM_WRITE_INDEX).
pub const PARAM_WRITE_INDEX: u32 = x4::data::pathing_manager::global::STATE_BUFFER_INDEX_WRITE.rva;
/// A record's slot block: object, then the vector (C's JOIN_PARAMB_VECTOR).
pub const PARAMB_VECTOR: usize = 0x140;
/// The block's portable ID (C's JOIN_PARAMB_ID).
pub const PARAMB_ID: usize = 0x150;
/// The block's time (C's JOIN_PARAMB_TIME).
pub const PARAMB_TIME: usize = 0x158;
/// The block's tail (C's JOIN_PARAMB_TAIL).
pub const PARAMB_TAIL: usize = 0x160;
/// The block's four 0 bytes (C's JOIN_PARAMB_PAD).
pub const PARAMB_PAD: usize = 0x17c;
const _: () = assert!(PARAMB_TAIL + PARAM_TAIL_LEN == PARAMB_PAD && PARAMB_PAD + 4 == PARAM_SLOT);
/// Padding and a per-process cache inside the flight parameter object {at, bytes}: carried as 0; the joiner
/// keeps its own (C's join_param_padding).
const PARAM_PADDING: [(usize, usize); 4] = [(0x5c, 4), (0xe9, 3), (0xf0, 16), (0x13c, 4)];

/// A dock controller's owner.
const DOCK_OWNER: usize = 0x70;
/// A dock controller's start time.
const DOCK_TIME: usize = 0x60;
/// A dock controller's animation.
const DOCK_ANIMATION: usize = 0x120;
/// An undock controller's animation.
const UNDOCK_ANIMATION: usize = 0xc0;
/// A dock controller's two option bytes.
const DOCK_OPTION: usize = 0x124;
/// An undock controller's option byte.
const UNDOCK_OPTION: usize = 0xc4;
/// The vectors an undock controller has.
const UNDOCK_VECTORS: usize = 8;

impl RouteRecord {
    /// All zero (C's memset).
    pub const ZERO: RouteRecord = RouteRecord {
        portable: 0,
        kind: 0,
        list: 0,
        index: 0,
        flags: 0,
        reserved: 0,
        refs: [0; ROUTE_REFS],
        data: [0; ROUTE_DATA],
    };
}

impl ParamRecord {
    /// All zero (C's memset).
    pub const ZERO: ParamRecord =
        ParamRecord { portable: 0, flags: 0, reserved: 0, slot: [[0; PARAM_SLOT]; PARAM_ROLES] };
}

impl DockRecord {
    /// All zero (C's memset).
    pub const ZERO: DockRecord = DockRecord {
        portable: 0,
        kind: 0,
        flags: 0,
        time: 0,
        animation: 0,
        option: [0; 2],
        reserved: 0,
        xyz: [0; DOCK_VECTORS * 3],
    };
}

/// The u64 at `at` of a byte buffer.
fn word(bytes: &[u8], at: usize) -> u64 {
    u64::from_ne_bytes(bytes[at..at + 8].try_into().expect("8 bytes"))
}

/// A point's carried bytes from an entry and its sub-point (None without one); +0x7f is carried as 0 (C's
/// join_route_pack).
pub fn route_pack(entry: &[u8], sub: Option<&[u8]>, data: &mut [u8]) {
    data[..ROUTE_DATA].fill(0);
    data[..0x48].copy_from_slice(&entry[0x20..0x68]);
    data[0x48..0x68].copy_from_slice(&entry[0x70..0x90]);
    data[0x48 + 0xf] = 0;
    if let Some(sub) = sub {
        data[0x68..0xa8].copy_from_slice(&sub[0x20..0x60]);
    }
}

/// ROUTE (and STEERPT) records' order: by Agent, kind, list, index (C's join_route_cmp).
pub fn route_order(a: &RouteRecord, b: &RouteRecord) -> i32 {
    (a.portable, a.kind, a.list, a.index).cmp(&(b.portable, b.kind, b.list, b.index)) as i32
}

/// The saver's portable ID of a runtime ID; sets `flags` bit `slot` when a runtime ID has none (C's
/// join_route_portable).
pub fn route_portable(runtime: u64, flags: &mut u32, slot: u32) -> u64 {
    let portable = if runtime != 0 { c_api::portable_key(runtime) } else { 0 };
    if runtime != 0 && portable == 0 {
        *flags |= 1 << slot;
    }
    portable
}

/// What join_route_entry found.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Entry {
    /// An entry or its sub-point is unreadable (C's 0).
    Unreadable,
    /// Not the FlightPoint or NavPoint the record carries (C's -1).
    Other,
    /// A FlightPoint, with its NavPoint when it has one (C's 1).
    Point,
}

/// One entry of a waypoint vector and its sub-point, read in place into `entry` and `sub`; `subp` the sub-point's
/// address (0 without one; set as soon as the entry is read, as C's) (C's join_route_entry).
pub fn route_entry(at: usize, entry: &mut [u8], sub: &mut [u8], subp: &mut usize) -> Entry {
    let reader = c_api::reader();
    *subp = 0;
    if !reader.read_into(Address::new(at), &mut entry[..AGENT_WAYPOINT]) {
        return Entry::Unreadable;
    }
    *subp = word(entry, ROUTE_SUBPOINT) as usize;
    if word(entry, 0) as usize != image::p(ROUTE_POINT_VT) as usize {
        return Entry::Other;
    }
    if *subp != 0 {
        if !reader.read_into(Address::new(*subp), &mut sub[..ROUTE_SUBSIZE]) {
            return Entry::Unreadable;
        }
        if word(sub, 0) as usize != image::p(ROUTE_NAV_VT) as usize {
            return Entry::Other;
        }
    }
    Entry::Point
}

/// One waypoint's ROUTE record from its entry and sub-point (C's loop body in join_capture_route).
pub fn route_point(portable: u64, list: u16, index: u16, entry: &[u8], sub: Option<&[u8]>) -> RouteRecord {
    let mut p = RouteRecord { portable, kind: ROUTE_POINT, list, index, ..RouteRecord::ZERO };
    p.refs[0] = route_portable(word(entry, POINT_ID), &mut p.flags, 0);
    if word(entry, POINT_CONNECTION) != 0 {
        p.flags |= ROUTE_CONN;
    }
    if let Some(sub) = sub {
        p.flags |= ROUTE_SUB;
        p.refs[1] = route_portable(word(sub, POINT_ID), &mut p.flags, 1);
        if word(sub, POINT_CONNECTION) != 0 {
            p.flags |= ROUTE_SUB_CONN;
        }
    }
    route_pack(entry, sub, &mut p.data);
    p
}

/// The saver: an Agent's ROUTE head and points (`linear`: its model is linear; `word`: the model's SetState
/// word) (C's join_capture_route). False with the refusal note.
pub fn capture_route(
    t: Tables,
    agent: Address,
    portable: u64,
    linear: bool,
    word: u64,
    cap: &mut u32,
) -> bool {
    let reader = c_api::reader();
    let mut h = RouteRecord { portable, kind: ROUTE_HEAD, ..RouteRecord::ZERO };
    let mut v = [[0usize; 3]; 2];
    let (mut n, mut room) = ([0u64; 2], 0u64);
    let [applied, pending] = &mut v;
    let (waypoints, later) = (agent.offset(AGENT_WAYPOINTS), agent.offset(AGENT_PENDING));
    let vectors = flight_read::flight_vector(waypoints, AGENT_WAYPOINT, applied, &mut n[0], &mut room)
        && flight_read::flight_vector(later, AGENT_WAYPOINT, pending, &mut n[1], &mut room);
    if !vectors || n[0] > 0xffff || n[1] > 0xffff {
        return c_api::note_route(portable, c"vectors");
    }
    if linear {
        h.flags |= ROUTE_LINEAR;
        h.refs[0] = route_portable(word, &mut h.flags, 0);
    }
    if c_api::forced_ref_on.get() != 0 {
        let Some(id) = reader.read::<u64>(agent.offset(AGENT_FORCED_REF)) else {
            return c_api::note_route(portable, c"forced");
        };
        h.flags |= ROUTE_FORCED;
        let key = route_portable(id, &mut h.flags, ROUTE_FORCE_BIT);
        h.data[ROUTE_FORCE_AT..ROUTE_FORCE_AT + 8].copy_from_slice(&key.to_ne_bytes());
    }
    for i in 0..ROUTE_IDS {
        let Some(id) = reader.read::<u64>(agent.offset(c_api::route_id_at(i))) else {
            return c_api::note_route(portable, c"ids");
        };
        h.refs[1 + i] = route_portable(id, &mut h.flags, 1 + i as u32);
    }
    h.data[..2].copy_from_slice(&(n[0] as u16).to_ne_bytes());
    h.data[2..4].copy_from_slice(&(n[1] as u16).to_ne_bytes());
    for i in 0..ROUTE_BYTES {
        let Some(byte) = reader.read::<u8>(agent.offset(c_api::route_byte_at(i))) else {
            return c_api::note_route(portable, c"bytes");
        };
        h.data[4 + i] = byte;
    }
    let Some(f70) = reader.read::<[u8; 4]>(agent.offset(ROUTE_F70)) else {
        return c_api::note_route(portable, c"bytes");
    };
    h.data[12..16].copy_from_slice(&f70);
    if n[0] > u64::from(ROUTE_POINTS) || n[1] > u64::from(ROUTE_POINTS) {
        h.flags |= ROUTE_OTHER;
    }
    let points = c_api::route_points();
    let mut np = 0;
    'lists: for list in 0..2 {
        if (h.flags & ROUTE_OTHER) != 0 {
            break;
        }
        for k in 0..n[list] {
            let (mut entry, mut sub, mut subp) = ([0u8; AGENT_WAYPOINT], [0u8; ROUTE_SUBSIZE], 0usize);
            let at = v[list][0].wrapping_add(k as usize * AGENT_WAYPOINT);
            match route_entry(at, &mut entry, &mut sub, &mut subp) {
                Entry::Unreadable => return c_api::note_route_entry(portable, list as u32, k),
                Entry::Other => {
                    h.flags |= ROUTE_OTHER;
                    continue 'lists;
                }
                Entry::Point => {}
            }
            let sub = (subp != 0).then_some(&sub[..]);
            points[np] = route_point(portable, list as u16, k as u16, &entry, sub);
            np += 1;
        }
    }
    if (h.flags & ROUTE_OTHER) != 0 {
        np = 0;
    }
    if !t.push_route(cap, &h) {
        return c_api::note_text(c"memory");
    }
    for p in &points[..np] {
        if !t.push_route(cap, p) {
            return c_api::note_text(c"memory");
        }
    }
    true
}

/// The pathing selectors (read, write), which X4 flips each frame with a step: None unless one is 0 and the
/// other 1, or unreadable (C's join_param_selectors).
pub fn param_selectors() -> Option<(u32, u32)> {
    let reader = c_api::reader();
    let read = reader.read::<u32>(Address::new(image::p(PARAM_READ_INDEX) as usize))?;
    let write = reader.read::<u32>(Address::new(image::p(PARAM_WRITE_INDEX) as usize))?;
    (read <= 1 && write <= 1 && read + write == 1).then_some((read, write))
}

/// A role's slot in the Agent: read and write by their selectors, own fixed (C's join_param_offset).
pub fn param_offset(role: u32, read: u32, write: u32) -> u32 {
    match role {
        0 => read.wrapping_mul(PARAM_STRIDE),
        1 => write.wrapping_mul(PARAM_STRIDE),
        _ => PARAM_OWN,
    }
}

/// The flight parameter object's padding into `to`: from `from`, or 0 without one (C's join_param_pad_copy).
pub fn param_pad_copy(to: &mut [u8], from: Option<&[u8]>) {
    for (at, len) in PARAM_PADDING {
        match from {
            Some(from) => to[at..at + len].copy_from_slice(&from[at..at + len]),
            None => to[at..at + len].fill(0),
        }
    }
}

/// A slot's carried bytes as a record's block, with `id` where the block holds it (C's join_param_pack).
pub fn param_pack(slot: &[u8], id: u64, block: &mut [u8]) {
    block[..PARAM_SLOT].fill(0);
    block[..PARAM_OBJECT].copy_from_slice(&slot[..PARAM_OBJECT]);
    param_pad_copy(block, None);
    block[PARAMB_VECTOR..PARAMB_VECTOR + 16].copy_from_slice(&slot[PARAM_VECTOR..PARAM_VECTOR + 16]);
    block[PARAMB_ID..PARAMB_ID + 8].copy_from_slice(&id.to_ne_bytes());
    block[PARAMB_TIME..PARAMB_TIME + 8].copy_from_slice(&slot[PARAM_TIME..PARAM_TIME + 8]);
    block[PARAMB_TAIL..PARAMB_PAD].copy_from_slice(&slot[PARAM_TAIL..PARAM_TAIL + PARAM_TAIL_LEN]);
}

/// PARAM records' order: by portable key (C's join_param_cmp).
pub fn param_order(a: &ParamRecord, b: &ParamRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}

/// The saver: an Agent's three slots by role, each slot's runtime ID field as a portable ID (C's
/// join_capture_param). False with the refusal note.
pub fn capture_param(t: Tables, agent: Address, portable: u64, cap: &mut u32) -> bool {
    let reader = c_api::reader();
    let mut r = ParamRecord { portable, ..ParamRecord::ZERO };
    let Some((read, write)) = param_selectors() else {
        return c_api::note_param_selectors(portable);
    };
    let mut slot = [0u8; PARAM_SPAN];
    for role in 0..PARAM_ROLES {
        let at = agent.offset(param_offset(role as u32, read, write) as usize);
        if !reader.read_into(at, &mut slot) {
            return c_api::note_param_role(portable, role as u32);
        }
        let id = route_portable(word(&slot, PARAM_ID), &mut r.flags, role as u32);
        param_pack(&slot, id, &mut r.slot[role]);
    }
    t.push_param(cap, &r) || c_api::note_text(c"memory")
}

/// A dock or undock controller's vtable (C's join_dock_kind).
pub fn dock_kind(kind: u32) -> bool {
    kind == DOCK_VTABLE || kind == UNDOCK_VTABLE
}

/// A vector's place in a dock controller: 0..3 at +0x20, the rest from +0x80 (a dock controller's 12 and 13 at
/// +0x100) (C's join_dock_at).
pub fn dock_at(k: u32) -> u32 {
    if k < 4 { 0x20 + 16 * k } else { (0x80u32).wrapping_add(16u32.wrapping_mul(k.wrapping_sub(4))) }
}

/// A dock or undock controller's census fields (determinism/flight/dock.h dock_controller_state) into `r` in
/// place, its portable ID kept (C's join_dock_read). False: unreadable, not `object`'s, or an option byte past 1.
pub fn dock_read(controller: Address, object: Address, kind: u32, r: &mut DockRecord) -> bool {
    let reader = c_api::reader();
    let undock = kind == UNDOCK_VTABLE;
    let vectors = if undock { UNDOCK_VECTORS } else { DOCK_VECTORS };
    *r = DockRecord { portable: r.portable, kind, ..DockRecord::ZERO };
    let owner = reader.read::<usize>(controller.offset(DOCK_OWNER));
    if owner != Some(object.value()) {
        return false;
    }
    let animation = if undock { UNDOCK_ANIMATION } else { DOCK_ANIMATION };
    let (option, options) = if undock { (UNDOCK_OPTION, 1) } else { (DOCK_OPTION, 2) };
    let fields = read_in_place(reader, controller.offset(DOCK_TIME), &mut r.time)
        && read_in_place(reader, controller.offset(animation), &mut r.animation)
        && reader.read_into(controller.offset(option), &mut r.option[..options]);
    if !fields || r.option[0] > 1 || r.option[1] > 1 {
        return false;
    }
    (0..vectors).all(|k| {
        let lanes = slice_mut(r.xyz[3 * k..].as_mut_ptr().cast::<u8>(), 12);
        reader.read_into(controller.offset(dock_at(k as u32) as usize), lanes)
    })
}

/// DOCK records' order: by portable key (C's join_dock_cmp).
pub fn dock_order(a: &DockRecord, b: &DockRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}
