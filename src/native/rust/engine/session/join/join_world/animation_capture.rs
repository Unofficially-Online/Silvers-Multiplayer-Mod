//! The join's skeleton and animation savers (session/join/join_world/capture/animation.h, its first half): IKV
//! (every IK joint's value, time, rate and target, walked through the skeleton's groups; the admission writes
//! them where the joiner's skeleton has the same joint and lists the shapes it refused) and ANIS / ANIL (every
//! made part animation sequence with its unit: times, queue keys and signature, the unit's states, and the
//! listeners waiting in it; the admission writes the session's times, or gives a unit the session's state,
//! next state and queue, and makes the session's waiting listeners where the joiner's unit has none). Every X4
//! read goes through the join's reader. Kept C, reached by import: the walk's refusal note (join_ikv_why /
//! join_ikv_seen, the IK trace reads them), the refusal texts, the joiner's write (join_poke), X4's three calls
//! the admission makes (join_anis_set / join_anis_push / join_anil_make: tests replace them) and every counter
//! (the JOIN status row reads them by name).
use x4::Address;
use x4::Row;
use x4::c::*;
use x4::image::{self, IMAGE_SPAN};

use super::c_api::{self, Tables};
use super::health_read::read_in_place;
use super::records::*;

/// An object's animation container (C's JOIN_IKV_CONTAINER, JOIN_ANIS_CONTAINER).
pub const IKV_CONTAINER: usize = 0x208;
/// The container's skeleton (C's JOIN_IKV_SKELETON) ...
pub const IKV_SKELETON: usize = 0x48;
/// ... the skeleton's group vector, 0x18 bytes a group (C's JOIN_IKV_GROUP_VEC) ...
pub const IKV_GROUP_VEC: usize = 0x10;
/// ... a joint's bytes (C's JOIN_IKV_JOINT) ...
pub const IKV_JOINT: usize = 0x680;
/// ... a joint's vbtable (C's JOIN_IKV_VBT) ...
pub const IKV_VBT: u32 = 0x2c4_50c0;
/// ... and its carried state (C's JOIN_IKV_AT).
pub const IKV_AT: usize = 0x08;
/// A sequence's bytes in the container's array (C's JOIN_ANIS_SEQ).
pub const ANIS_SEQ: usize = 0x90;
/// The animation unit's vtable (C's JOIN_ANIS_UNIT_VT).
pub const ANIS_UNIT_VT: u32 = 0x2c8_0090;
/// The most sequences of one object (C's JOIN_ANIS_PARTS) ...
pub const ANIS_PARTS: usize = 4096;
/// ... stages of one queue (C's JOIN_ANIS_STAGES) ...
pub const ANIS_STAGES: usize = 64;
/// ... and listeners of one unit carried (C's JOIN_ANIS_LISTENERS).
pub const ANIS_LISTENERS: usize = 16;
/// The class of a listener waiting for the cockpit (C's JOIN_ANIL_COCKPIT_VT) ...
pub const ANIL_COCKPIT_VT: u32 = 0x2c7_8290;
/// ... and of one waiting at a fence (C's JOIN_ANIL_FENCE_VT): the two the admission makes.
pub const ANIL_FENCE_VT: u32 = 0x2c7_a628;
/// A unit's states list: its pointer at the unit ...
const UNIT_STATES: usize = 0x38;
/// ... its states at most.
const UNIT_STATES_MAX: usize = 1024;
/// A template stage's bytes ...
const STAGE: usize = 0x100;
/// ... and a template's stages at most.
const TEMPLATE_STAGES: usize = 4096;
/// A skeleton group's bytes.
const IKV_GROUP: usize = 0x18;
/// The FNV-1a start of a queue's signature ...
const SIG_START: u32 = 0x811c_9dc5;
/// ... and its step.
const SIG_STEP: u32 = 0x0100_0193;

/// C's `v >= image && X4R(v) < JOIN_FLIGHT_IMAGE`: the 9.00 RVA of an address in the image, None outside.
pub fn in_image(v: usize) -> Option<usize> {
    let rva = image::rva900_of(Address::new(v));
    (v >= image::base() as usize && rva < IMAGE_SPAN as usize).then_some(rva)
}

/// A refusal of the IKV walk: why (1 group vector, 2 its size, 3 a joint array, 4 a vbtable) and what was seen.
fn ikv_refuse(why: c_uint, seen: usize) -> i32 {
    c_api::ikv_why.set(why);
    c_api::ikv_seen.set(seen);
    -1
}

/// Calls `visit` for each joint of an object's skeleton (group, joint, its address): 0 no skeleton, 1 walked,
/// -1 a shape the walk does not know, found by the first pass (C's join_ikv_walk).
pub fn ikv_walk(object: Address, visit: &mut dyn FnMut(u16, u16, Address)) -> i32 {
    let reader = c_api::reader();
    if object.is_null() {
        return 0;
    }
    let container = reader.read::<Address>(object.offset(IKV_CONTAINER)).unwrap_or(Address::NULL);
    if container.is_null() {
        return 0;
    }
    let skeleton = reader.read::<Address>(container.offset(IKV_SKELETON)).unwrap_or(Address::NULL);
    if skeleton.is_null() {
        return 0;
    }
    let Some([g0, g1]) = reader.read::<[usize; 2]>(skeleton.offset(IKV_GROUP_VEC)) else {
        return ikv_refuse(1, 0);
    };
    if g0 == g1 {
        return 0;
    }
    if g1 < g0 || (g1 - g0) % IKV_GROUP != 0 || (g1 - g0) / IKV_GROUP > IKV_GROUPS {
        return ikv_refuse(2, g1.wrapping_sub(g0));
    }
    let vbt_want = image::address(IKV_VBT).value();
    for pass in 0..2 {
        // the first pass checks the whole skeleton, the second visits
        for g in (g0..g1).step_by(IKV_GROUP) {
            let mut jb = [0usize; 2];
            let read = read_in_place(reader, Address::new(g), &mut jb);
            if !read
                || jb[1] < jb[0]
                || (jb[1] - jb[0]) % IKV_JOINT != 0
                || (jb[1] - jb[0]) / IKV_JOINT > IKV_JOINTS
            {
                return ikv_refuse(3, jb[1].wrapping_sub(jb[0]));
            }
            for j in (jb[0]..jb[1]).step_by(IKV_JOINT) {
                if pass == 0 {
                    let mut vbt = 0usize;
                    if !read_in_place(reader, Address::new(j), &mut vbt) || vbt != vbt_want {
                        return ikv_refuse(4, in_image(vbt).unwrap_or(vbt));
                    }
                    continue;
                }
                visit(((g - g0) / IKV_GROUP) as u16, ((j - jb[0]) / IKV_JOINT) as u16, Address::new(j));
            }
        }
    }
    1
}

/// IKV records' order: by portable key, group, joint (C's join_ikv_cmp).
pub fn ikv_order(a: &IkvRecord, b: &IkvRecord) -> i32 {
    (a.portable, a.group, a.joint).cmp(&(b.portable, b.group, b.joint)) as i32
}

/// IKV: every keyed object's joints, sorted by C's qsort; a table that cannot grow ends the capture (C's
/// join_capture_ikv).
pub fn capture_ikv(t: Tables) {
    let reader = c_api::reader();
    let mut cap = 0u32;
    let mut full = false;
    for i in 0..t.id_count() {
        if full {
            break;
        }
        let (runtime, portable) = t.id(i);
        if portable == 0 {
            continue;
        }
        let _ = ikv_walk(c_api::object(runtime), &mut |group, joint, at| {
            if full {
                return;
            }
            let mut r = IkvRecord { portable, group, joint, pad: 0, state: [0; IKV_STATE] };
            if reader.read_into(at.offset(IKV_AT), &mut r.state) && !t.push_ikv(&mut cap, &r) {
                full = true;
            }
        });
    }
    if t.ikv_count() > 1 {
        t.sort_ikv();
    }
}

/// One joint of the joiner's: the session's state written where it has the record and differs, counted (C's
/// join_ikv_admit_one; C's binary search, probe for probe).
fn ikv_admit_one(ikv: &[IkvRecord], portable: u64, group: u16, joint: u16, at: Address) {
    let key = IkvRecord { portable, group, joint, pad: 0, state: [0; IKV_STATE] };
    let (mut lo, mut hi) = (0usize, ikv.len());
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        if ikv_order(&ikv[mid], &key) < 0 {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    let add = |counter: &CVar<u64>| counter.set(counter.get().wrapping_add(1));
    if lo >= ikv.len() || ikv_order(&ikv[lo], &key) != 0 {
        add(&c_api::ikv_missing);
        return;
    }
    let mut own = [0u8; IKV_STATE];
    if !c_api::reader().read_into(at.offset(IKV_AT), &mut own) {
        add(&c_api::ikv_missing);
    } else if own == ikv[lo].state || c_api::poke(at.offset(IKV_AT), &ikv[lo].state) == 0 {
        add(&c_api::ikv_equal);
    } else {
        add(&c_api::ikv_written);
    }
}

/// The IKV admission: every keyed object's joints; the first eight refused shapes listed in the refusal text
/// as portable/type RVA/why/seen (C's join_admit_ikv).
pub fn admit_ikv(s: Tables, mine: Tables) {
    let reader = c_api::reader();
    let ikv = s.ikv();
    for counter in [&c_api::ikv_written, &c_api::ikv_equal, &c_api::ikv_missing, &c_api::ikv_shape] {
        counter.set(0);
    }
    let refused = c_api::ikv_refused();
    refused[0] = b'-';
    refused[1] = 0;
    let room = refused.len();
    let mut row = Row::begin(refused);
    for i in 0..mine.id_count() {
        let (runtime, portable) = mine.id(i);
        if portable == 0 {
            continue;
        }
        let o = c_api::object(runtime);
        if ikv_walk(o, &mut |group, joint, at| ikv_admit_one(ikv, portable, group, joint, at)) >= 0 {
            continue;
        }
        let shape = c_api::ikv_shape.get() + 1;
        c_api::ikv_shape.set(shape);
        if shape <= 8 && row.len() + 64 < room {
            let rva = reader.read::<usize>(o).and_then(in_image).unwrap_or(0);
            if !row.is_empty() {
                row.append_text(",");
            }
            let (why, seen) = (c_api::ikv_why.get(), c_api::ikv_seen.get() as u64);
            row.append_hex_u64(portable).append_text("/").append_hex(rva as u32).append_text("/");
            row.append_uint(why).append_text("/").append_hex_u64(seen);
        }
    }
}

/// C's `memcpy(&v, raw + at, 8)`: a word of a sequence's bytes.
fn word(raw: &[u8; ANIS_SEQ], at: usize) -> u64 {
    let mut b = [0u8; 8];
    b.copy_from_slice(&raw[at..at + 8]);
    u64::from_le_bytes(b)
}

/// A made sequence with its unit as a record (portable and part are the caller's), its unit into `unit_out`;
/// false when it is not one or has a shape this does not know (C's join_anis_read_unit).
pub fn anis_read_unit(seq: Address, r: &mut AnisRecord, unit_out: Option<&mut Address>) -> bool {
    let reader = c_api::reader();
    let mut raw = [0u8; ANIS_SEQ];
    if !reader.read_into(seq, &mut raw) || raw[0x88] & 1 == 0 {
        return false;
    }
    let (tmpl, unit) = (word(&raw, 0x48) as usize, word(&raw, 0x50) as usize);
    let (cap, count) = (word(&raw, 0x30), word(&raw, 0x38));
    if tmpl == 0 || unit == 0 || count > ANIS_STAGES as u64 || (cap == 4 && count > 4) {
        return false;
    }
    let unit = Address::new(unit);
    if reader.read::<usize>(unit) != Some(image::address(ANIS_UNIT_VT).value())
        || reader.read::<usize>(unit.offset(8)) != Some(seq.value())
    {
        return false;
    }
    let n = count as usize;
    let mut stages = [0usize; ANIS_STAGES];
    if n != 0 && cap == 4 {
        for (i, stage) in stages[..n].iter_mut().enumerate() {
            *stage = word(&raw, 0x10 + 8 * i) as usize;
        }
    } else if n != 0 {
        let data = word(&raw, 0x10) as usize;
        let bytes = slice_mut(stages.as_mut_ptr().cast::<u8>(), n * 8);
        if data == 0 || !reader.read_into(Address::new(data), bytes) {
            return false;
        }
    }
    let tmpl = Address::new(tmpl);
    let Some(tb) = reader.read::<usize>(tmpl.offset(0x28)) else {
        return false;
    };
    let Some(te) = reader.read::<usize>(tmpl.offset(0x30)) else {
        return false;
    };
    let mut sig = SIG_START;
    r.first = u32::MAX;
    r.keys = [0; ANIS_KEYS];
    for (i, &stage) in stages[..n].iter().enumerate() {
        let mut index = u32::MAX;
        if (tb..te).contains(&stage) && (stage - tb) & 0xff == 0 {
            index = ((stage - tb) >> 8) as u32;
        }
        let key = if stage != 0 { reader.read::<u64>(Address::new(stage)) } else { None };
        let Some(key) = key else {
            return false;
        };
        if i == 0 {
            r.first = index;
        }
        if i < ANIS_KEYS {
            r.keys[i] = key;
        }
        sig = (sig ^ key as u32).wrapping_mul(SIG_STEP);
        sig = (sig ^ (key >> 32) as u32).wrapping_mul(SIG_STEP);
    }
    r.stages = count as u16;
    r.flags = raw[0x88];
    r.sig = sig;
    r.state = 0;
    r.next = 0;
    r.pending = 0;
    // a failed read may leave part of a state written, as C's
    if let Some(state) = reader.read::<usize>(unit.offset(0x28)).filter(|&s| s != 0) {
        let _ = read_in_place(reader, Address::new(state), &mut r.state);
    }
    if let Some(next) = reader.read::<usize>(unit.offset(0x30)).filter(|&s| s != 0) {
        let _ = read_in_place(reader, Address::new(next), &mut r.next);
    }
    if let Some([p0, p1]) = reader.read::<[usize; 2]>(unit.offset(0x40)).filter(|p| p[1] >= p[0]) {
        r.pending = ((p1 - p0) / 8).min(255) as u8;
    }
    r.start = word(&raw, 0x08);
    r.w70 = u64::from(word(&raw, 0x70) != 0);
    r.w78 = word(&raw, 0x78);
    r.w80 = word(&raw, 0x80);
    if let Some(out) = unit_out {
        *out = unit;
    }
    true
}

/// Calls `visit` for every sequence of an object's array (part, its address): 0 it has none, -1 an array this
/// does not know, else 1 (C's join_anis_walk).
pub fn anis_walk(object: Address, visit: &mut dyn FnMut(u32, Address)) -> i32 {
    let reader = c_api::reader();
    if object.is_null() {
        return 0;
    }
    let Some(container) = reader.read::<usize>(object.offset(IKV_CONTAINER)).filter(|&c| c != 0) else {
        return 0;
    };
    let Some([v0, v1]) = reader.read::<[usize; 2]>(Address::new(container)) else {
        return -1;
    };
    if v1 < v0 || (v1 - v0) % ANIS_SEQ != 0 || (v1 - v0) / ANIS_SEQ > ANIS_PARTS {
        return -1;
    }
    for s in (v0..v1).step_by(ANIS_SEQ) {
        visit(((s - v0) / ANIS_SEQ) as u32, Address::new(s));
    }
    i32::from(v1 > v0)
}

/// ANIS records' order: by portable key, part (C's join_anis_cmp).
pub fn anis_order(a: &AnisRecord, b: &AnisRecord) -> i32 {
    (a.portable, a.part).cmp(&(b.portable, b.part)) as i32
}

/// ANIL records' order: by portable key, part, place (C's join_anil_cmp).
pub fn anil_order(a: &AnilRecord, b: &AnilRecord) -> i32 {
    (a.portable, a.part, a.place).cmp(&(b.portable, b.part, b.place)) as i32
}

/// One sequence into ANIS and its unit's waiting listeners into ANIL; false when a table cannot grow (C's
/// join_anis_capture_one).
fn anis_capture_one(t: Tables, caps: &mut (u32, u32), portable: u64, part: u32, seq: Address) -> bool {
    let reader = c_api::reader();
    let mut r = AnisRecord::default();
    let mut unit = Address::NULL;
    if !anis_read_unit(seq, &mut r, Some(&mut unit)) {
        return true;
    }
    r.portable = portable;
    r.part = part;
    if !t.push_anis(&mut caps.0, &r) {
        return false;
    }
    if r.pending == 0 {
        return true;
    }
    let Some([p0, p1]) = reader.read::<[usize; 2]>(unit.offset(0x40)).filter(|p| p[1] >= p[0]) else {
        return true;
    };
    for p in (p0..p1).step_by(8).take(ANIS_LISTENERS) {
        let mut l = AnilRecord { portable, part, place: ((p - p0) / 8) as u16, ..AnilRecord::default() };
        let listener = Address::new(reader.read::<usize>(Address::new(p)).unwrap_or(0));
        let vt = if listener.is_null() { None } else { reader.read::<usize>(listener) };
        if let Some(rva) = vt.and_then(in_image) {
            l.cls = rva as u32;
            if let Some(target) = reader.read::<u64>(listener.offset(0x18)).filter(|&v| v != 0) {
                l.target = c_api::portable_key(target);
            }
            let _ = read_in_place(reader, listener.offset(0x20), &mut l.flag);
        }
        if !t.push_anil(&mut caps.1, &l) {
            return false;
        }
    }
    true
}

/// ANIS / ANIL: every keyed object's made sequences and their units' waiting listeners, both sorted by C's
/// qsort; a table that cannot grow ends the capture (C's join_capture_anis).
pub fn capture_anis(t: Tables) {
    let mut caps = (0u32, 0u32);
    let mut full = false;
    for i in 0..t.id_count() {
        if full {
            break;
        }
        let (runtime, portable) = t.id(i);
        if portable == 0 {
            continue;
        }
        let _ = anis_walk(c_api::object(runtime), &mut |part, seq| {
            if !full && !anis_capture_one(t, &mut caps, portable, part, seq) {
                full = true;
            }
        });
    }
    if t.anis_count() > 1 {
        t.sort_anis();
    }
    if t.anil_count() > 1 {
        t.sort_anil();
    }
}

/// A state of the unit's by its key; NULL when none (C's join_anis_state_of).
pub fn anis_state_of(unit: Address, key: u64) -> Address {
    let reader = c_api::reader();
    if key == 0 {
        return Address::NULL;
    }
    let Some(list) = reader.read::<usize>(unit.offset(UNIT_STATES)).filter(|&l| l != 0) else {
        return Address::NULL;
    };
    let Some([v0, v1]) = reader.read::<[usize; 2]>(Address::new(list)) else {
        return Address::NULL;
    };
    if v1 < v0 || (v1 - v0) / 8 > UNIT_STATES_MAX {
        return Address::NULL;
    }
    for p in (v0..v1).step_by(8) {
        let Some(state) = reader.read::<usize>(Address::new(p)).filter(|&s| s != 0) else {
            continue;
        };
        if reader.read::<u64>(Address::new(state)) == Some(key) {
            return Address::new(state);
        }
    }
    Address::NULL
}

/// A stage of the sequence's template by its key; 0 when none (C's join_anis_stage_of).
pub fn anis_stage_of(seq: Address, key: u64) -> usize {
    let reader = c_api::reader();
    if key == 0 {
        return 0;
    }
    let Some(tmpl) = reader.read::<usize>(seq.offset(0x48)).filter(|&t| t != 0) else {
        return 0;
    };
    let tmpl = Address::new(tmpl);
    let Some(tb) = reader.read::<usize>(tmpl.offset(0x28)) else {
        return 0;
    };
    let Some(te) = reader.read::<usize>(tmpl.offset(0x30)) else {
        return 0;
    };
    if te < tb || (te - tb) % STAGE != 0 || (te - tb) / STAGE > TEMPLATE_STAGES {
        return 0;
    }
    (tb..te).step_by(STAGE).find(|&s| reader.read::<u64>(Address::new(s)) == Some(key)).unwrap_or(0)
}

/// The session's start and limits on a sequence; the cache and +0x70 cleared, as X4's start setter leaves
/// them (C's join_anis_write_times).
pub fn anis_write_times(seq: Address, r: &AnisRecord) {
    const NONE: u64 = 0xbff0_0000_0000_0000;
    let _ = c_api::poke(seq.offset(0x08), &r.start.to_le_bytes());
    let _ = c_api::poke(seq.offset(0x70), &0u64.to_le_bytes());
    let _ = c_api::poke(seq.offset(0x78), &r.w78.to_le_bytes());
    let _ = c_api::poke(seq.offset(0x80), &r.w80.to_le_bytes());
    let _ = c_api::poke(seq.offset(0x68), &NONE.to_le_bytes());
}

/// `counter` one higher.
fn add(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// The session's state, next state and queue on a unit of the joiner's; false when it cannot take them
/// (nothing written; why counted) (C's join_anis_restate).
pub fn anis_restate(owner: Address, seq: Address, unit: Address, own: &AnisRecord, r: &AnisRecord) -> bool {
    let why = c_api::anis_why();
    let refuse = |why: &mut [u64], k: usize| {
        why[k] = why[k].wrapping_add(1);
        false
    };
    if owner.is_null() || usize::from(r.stages) > ANIS_KEYS {
        return refuse(why, 0);
    }
    if r.state == 0 && own.state != 0 {
        return refuse(why, 1);
    }
    let state = anis_state_of(unit, r.state);
    if r.state != 0 && state.is_null() {
        return refuse(why, 2);
    }
    let next = anis_state_of(unit, r.next);
    if r.next != 0 && next.is_null() {
        return refuse(why, 3);
    }
    let mut stages = [0usize; ANIS_KEYS];
    for (stage, &key) in stages.iter_mut().zip(&r.keys).take(usize::from(r.stages)) {
        *stage = anis_stage_of(seq, key);
        if *stage == 0 {
            return refuse(why, 4);
        }
    }
    if !state.is_null() && own.state != r.state {
        let ((), ids) = c_api::admit_loaded(|| c_api::anis_set(owner, unit, state));
        c_api::anis_ids.set(c_api::anis_ids.get().wrapping_add(ids));
        add(&c_api::anis_restated);
        if c_api::reader().read::<usize>(unit.offset(0x28)) != Some(state.value()) {
            add(&c_api::anis_drift);
        }
    }
    // the queue emptied, as X4 empties a finished one, and filled in the session's order
    let _ = c_api::poke(seq.offset(0x38), &0u64.to_le_bytes());
    for &stage in &stages[..usize::from(r.stages)] {
        c_api::anis_push(seq, stage);
    }
    if let Some(flags) = c_api::reader().read::<u8>(seq.offset(0x88)) {
        let _ = c_api::poke(seq.offset(0x88), &[(flags & !4) | (r.flags & 4)]);
    }
    let _ = c_api::poke(unit.offset(0x30), &next.value().to_le_bytes());
    anis_write_times(seq, r);
    add(&c_api::anis_requeued);
    true
}

/// The session's waiting listeners on a unit that has none, made as X4 makes them (C's join_anil_admit).
fn anil_admit(c: &AnisAdmit<'_>, part: u32, unit: Address, own_pending: u8, r: &AnisRecord) {
    if r.pending == 0 && own_pending == 0 {
        return;
    }
    if own_pending == r.pending {
        c_api::anil_equal.set(c_api::anil_equal.get().wrapping_add(u64::from(own_pending)));
        return;
    }
    if own_pending != 0 || c_api::anis_state_on.get() == 0 {
        add(&c_api::anil_conflict);
        return;
    }
    let (anil, portable) = (c.s.anil(), c.portable);
    let key = AnilRecord { portable, part, ..AnilRecord::default() };
    let (mut lo, mut hi) = (0usize, anil.len());
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        if anil_order(&anil[mid], &key) < 0 {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    for l in anil[lo..].iter().take_while(|l| l.portable == portable && l.part == part) {
        let target = match l.target {
            0 => Address::NULL,
            key => c_api::object(c_api::runtime_of(c.mine, key)),
        };
        if (l.cls != ANIL_COCKPIT_VT && l.cls != ANIL_FENCE_VT) || target.is_null() {
            add(&c_api::anil_unknown);
            continue;
        }
        let (made, ids) = c_api::admit_loaded(|| c_api::anil_make(unit, l.cls, target, l.flag));
        c_api::anis_ids.set(c_api::anis_ids.get().wrapping_add(ids));
        add(if made { &c_api::anil_made } else { &c_api::anil_unknown });
    }
}

/// What the ANIS admission carries from object to object (C's join_anis_admit_ctx).
struct AnisAdmit<'a> {
    /// The session's tables.
    s: Tables,
    /// The joiner's.
    mine: Tables,
    /// The object's portable key.
    portable: u64,
    /// The object (the owner of its units' states).
    object: Address,
    /// The refusal text so far.
    refused: Row<'a>,
    /// Its room in bytes.
    room: usize,
    /// The session's records matched.
    matched: u64,
}

/// One sequence of the joiner's against the session's record (C's binary search): the difference counted and
/// listed, then the state and queue given, the listeners made or the times written (C's join_anis_admit_one).
fn anis_admit_one(c: &mut AnisAdmit<'_>, part: u32, seq: Address) {
    let mut own = AnisRecord::default();
    let mut unit = Address::NULL;
    if !anis_read_unit(seq, &mut own, Some(&mut unit)) {
        return;
    }
    let anis = c.s.anis();
    let key = AnisRecord { portable: c.portable, part, ..AnisRecord::default() };
    let (mut lo, mut hi) = (0usize, anis.len());
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        if anis_order(&anis[mid], &key) < 0 {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if lo >= anis.len() || anis_order(&anis[lo], &key) != 0 {
        add(&c_api::anis_missing);
        return;
    }
    let r = &anis[lo];
    c.matched = c.matched.wrapping_add(1);
    let kind = c_api::anis_kind();
    let other_state = own.state != r.state || own.next != r.next;
    let other_queue = own.stages != r.stages || own.keys[0] != r.keys[0] || own.sig != r.sig;
    if other_state {
        kind[4] = kind[4].wrapping_add(1);
    }
    if other_queue {
        let k = if own.stages != r.stages {
            0
        } else if own.keys[0] != r.keys[0] {
            1
        } else {
            2
        };
        kind[k] = kind[k].wrapping_add(1);
        let shape = c_api::anis_shape.get().wrapping_add(1);
        c_api::anis_shape.set(shape);
        if shape <= 6 && c.refused.len() + 72 < c.room {
            let row = &mut c.refused;
            if !row.is_empty() {
                row.append_text(",");
            }
            row.append_hex_u64(c.portable).append_text("/").append_uint(part).append_text("/");
            row.append_uint(u32::from(own.stages)).append_text(":").append_hex_u64(own.keys[0]);
            row.append_text(">").append_uint(u32::from(r.stages));
            row.append_text(":").append_hex_u64(r.keys[0]);
        }
    }
    let state_on = c_api::anis_state_on.get() != 0;
    let mut placed = false;
    if other_state || other_queue {
        placed = state_on && anis_restate(c.object, seq, unit, &own, r);
        if state_on && !placed {
            add(&c_api::anis_unplaced);
        }
    }
    anil_admit(c, part, unit, own.pending, r);
    if placed || other_queue {
        return;
    }
    if own.first != r.first {
        kind[3] = kind[3].wrapping_add(1);
    }
    if own.start == r.start && own.w78 == r.w78 && own.w80 == r.w80 {
        add(&c_api::anis_equal);
        return;
    }
    add(&c_api::anis_apart);
    if c_api::anis_on.get() == 0 {
        return;
    }
    anis_write_times(seq, r);
    add(&c_api::anis_written);
}

/// The ANIS admission: every keyed object's sequences of the joiner's against the session's records; the
/// session's records no sequence matched counted as absent (C's join_admit_anis).
pub fn admit_anis(s: Tables, mine: Tables) {
    for counter in [
        &c_api::anis_apart,
        &c_api::anis_written,
        &c_api::anis_equal,
        &c_api::anis_missing,
        &c_api::anis_shape,
        &c_api::anis_absent,
        &c_api::anis_restated,
        &c_api::anis_requeued,
        &c_api::anis_unplaced,
        &c_api::anis_drift,
        &c_api::anis_ids,
        &c_api::anil_made,
        &c_api::anil_equal,
        &c_api::anil_unknown,
        &c_api::anil_conflict,
    ] {
        counter.set(0);
    }
    c_api::anis_kind().fill(0);
    c_api::anis_why().fill(0);
    let refused = c_api::anis_refused();
    refused[0] = b'-';
    refused[1] = 0;
    let room = refused.len();
    let mut c = AnisAdmit {
        s,
        mine,
        portable: 0,
        object: Address::NULL,
        refused: Row::begin(refused),
        room,
        matched: 0,
    };
    for i in 0..mine.id_count() {
        let (runtime, portable) = mine.id(i);
        if portable == 0 {
            continue;
        }
        c.portable = portable;
        c.object = c_api::object(runtime);
        let object = c.object;
        let _ = anis_walk(object, &mut |part, seq| anis_admit_one(&mut c, part, seq));
    }
    let total = u64::from(s.anis_count());
    c_api::anis_absent.set(total.saturating_sub(c.matched));
}
