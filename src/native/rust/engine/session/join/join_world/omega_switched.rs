//! The join's saver of the steering ships' omega-switched controllers (session/join/join_world/capture/
//! objects_2.h, OMGS): a lead pursuit reads a vector from the Agent's OmegaSwitched controller, which
//! recomputes each axis lazily from its history; a joiner's axis that had not run since its reset returned
//! another vector. The capture takes both controllers raw for every Agent whose flight model is the steering
//! one, the never-written padding masked; the admission writes the bytes between the masks and the axes'
//! vectors where they differ, and a vector only by its size: an empty session vector empties the joiner's.
//! Every X4 read goes through the join's reader. Kept C, reached by import: the mask and vector tables (the
//! tests read them by name), the joiner's write (join_poke), the switch, the FLIGHT walk's capacity and every
//! counter (the JOIN status row reads them by name).
use x4::Address;
use x4::c::*;
use x4::image;

use super::agent_state;
use super::c_api::{self, Tables};
use super::records::*;

/// The controller's class (JPM::OmegaSwitched<JPVec3,double,MapCTC,3,20>).
pub const OMGS_VTABLE: u32 = 0x2a2_4338;
/// The Agent's motion block, which holds both controllers.
pub const OMGS_HOLDER: usize = 0xf80;
/// The vectors: 3 axes x 2 sub-objects.
pub const OMGS_VECTORS: usize = 6;
/// A vector's place in its axis sub-object: begin, end, capacity.
pub const OMGS_VECTOR_AT: usize = 0x168;
/// The two controllers' places in the motion block.
const OMGS_AT: [usize; 2] = [0xa0c8, 0x16398];
/// The controller's never-written padding: object offset and length.
const DATA_PAD: [(u16, u16); 5] = [(0x4c, 4), (0xf22, 6), (0xf8a, 6), (0x1014, 4), (0x1045, 3)];
/// The padding in each 0x1b0-byte axis sub-object: offset in the sub-object and length.
const SUB_PAD: [(u16, u16); 5] = [(0x130, 16), (0x164, 4), (0x194, 4), (0x1a1, 7), (0x1ac, 4)];
/// The room of C's mask table (join_omgs_mask[64]).
const OMGS_MASKS: usize = 64;
/// A vector's triple of pointers: 24 bytes.
const TRIPLE: usize = 24;

/// `counter` one higher.
fn add(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// The masks and the vectors' object offsets, read from C's tables.
struct Layout {
    /// The masked ranges: object offset and length (room for C's 64).
    table: [(usize, usize); OMGS_MASKS],
    /// The masks in use (join_omgs_nmask, at most 64).
    count: usize,
    /// The vectors' object offsets.
    vectors: [usize; OMGS_VECTORS],
}

impl Layout {
    /// C's tables as they stand (zero vectors until join_omgs_masks ran, as C reads them).
    fn read() -> Self {
        let count = (c_api::omgs_nmask.get() as usize).min(OMGS_MASKS);
        let table = core::array::from_fn(|k| if k < count { c_api::omgs_mask(k as c_uint) } else { (0, 0) });
        let vectors = core::array::from_fn(|v| c_api::omgs_vector(v as c_uint));
        Self { table, count, vectors }
    }

    /// The masks in use.
    fn masks(&self) -> &[(usize, usize)] {
        &self.table[..self.count]
    }

    /// [at, at + n) touches a vector triple (never written raw; C's join_omgs_in_vector).
    fn in_vector(&self, at: usize, n: usize) -> bool {
        self.vectors.iter().any(|&v| at < v + TRIPLE && v < at + n)
    }
}

/// C's join_omgs_masks: the tables filled once, the data's padding and each sub-object's, and each vector's
/// offset.
pub fn omgs_masks() {
    if c_api::omgs_nmask.get() != 0 {
        return;
    }
    let mut n: c_uint = 0;
    for (at, len) in DATA_PAD {
        c_api::omgs_set_mask(n, at, len);
        n += 1;
    }
    for axis in 0..3u16 {
        for s in 0..2u16 {
            let base = 0x50 + axis * 0x4f0 + if s != 0 { 0x340 } else { 0x190 };
            for (at, len) in SUB_PAD {
                c_api::omgs_set_mask(n, base + at, len);
                n += 1;
            }
            c_api::omgs_set_vector(c_uint::from(axis * 2 + s), base + OMGS_VECTOR_AT as u16);
        }
    }
    c_api::omgs_nmask.set(n);
}

/// The three pointers of a vector from 24 bytes.
fn triple(bytes: &[u8]) -> [u64; 3] {
    core::array::from_fn(|q| u64::from_le_bytes(bytes[8 * q..8 * q + 8].try_into().unwrap_or_default()))
}

/// A vector's pointers in order, its size a whole number of 8-byte entries.
fn well_formed(t: [u64; 3]) -> bool {
    t[0] <= t[1] && t[1] <= t[2] && (t[1] - t[0]).is_multiple_of(8)
}

/// The joiner's own vector at `at` against the session's size from the record's triple: emptied (end set to
/// begin, the joiner's storage kept) where the session's is empty (C's join_omgs_vector).
fn omgs_vector(o: Address, r: &OmgsRecord, at: usize) -> c_int {
    let from = at - OMGS_FROM;
    let s = triple(&r.data[from..from + TRIPLE]);
    let mut bytes = [0u8; TRIPLE];
    if !c_api::reader().read_into(o.offset(at), &mut bytes) {
        return 0;
    }
    let j = triple(&bytes);
    if !well_formed(s) || !well_formed(j) {
        add(&c_api::omgs_vec_differs);
        return 0;
    }
    let (ns, nj) = ((s[1] - s[0]) / 8, (j[1] - j[0]) / 8);
    if ns != 0 {
        add(if ns == nj { &c_api::omgs_vec_kept } else { &c_api::omgs_vec_differs });
        return 0;
    }
    if nj == 0 {
        add(&c_api::omgs_vec_equal);
        return 0;
    }
    let changed = c_api::poke(o.offset(at + 8), &j[0].to_le_bytes());
    add(&c_api::omgs_vec_cleared);
    changed
}

/// The Agent's controller `which` (0 or 1) when it is of the OmegaSwitched class (C's join_omgs_object).
fn omgs_object(agent: Address, which: u32) -> Option<Address> {
    if agent.is_null() || which > 1 {
        return None;
    }
    let reader = c_api::reader();
    let holder = reader.read::<usize>(agent.offset(OMGS_HOLDER)).filter(|&h| h != 0)?;
    let o = reader.read::<usize>(Address::new(holder).offset(OMGS_AT[which as usize])).filter(|&o| o != 0)?;
    let vt = reader.read::<usize>(Address::new(o))?;
    (vt == image::address(OMGS_VTABLE).value()).then_some(Address::new(o))
}

/// OMGS of one steering Agent: each of its two controllers raw, the padding zeroed; false with the note
/// "memory" on a full table. A new table starts `cap` at 0 (C's join_capture_omgs).
pub fn capture_omgs(t: Tables, agent: Address, portable: u64, cap: &mut u32) -> bool {
    omgs_masks();
    if !t.has_omgs() {
        *cap = 0;
    }
    let layout = Layout::read();
    let reader = c_api::reader();
    for which in 0..2u32 {
        let Some(o) = omgs_object(agent, which) else {
            continue;
        };
        let mut r = OmgsRecord { portable, which, pad: 0, data: [0; OMGS_BYTES] };
        if !reader.read_into(o.offset(OMGS_FROM), &mut r.data) {
            continue;
        }
        for &(at, len) in layout.masks() {
            r.data[at - OMGS_FROM..at - OMGS_FROM + len].fill(0);
        }
        if !t.push_omgs(cap, &r) {
            return c_api::note_text(c"memory");
        }
    }
    true
}

/// OMGS records' order: by portable key, then which (C's join_omgs_cmp).
pub fn omgs_order(a: &OmgsRecord, b: &OmgsRecord) -> i32 {
    (a.portable, a.which).cmp(&(b.portable, b.which)) as i32
}

/// The OMGS records sorted by C's qsort, kept once per (portable, which) (C's join_sort_omgs).
pub fn sort_omgs(t: Tables) {
    if t.omgs_count() > 1 {
        t.sort_omgs();
    }
    let records = t.omgs_mut();
    let key = |r: &OmgsRecord| (r.portable, r.which);
    let (mut k, mut i) = (0usize, 0usize);
    while i < records.len() {
        let twice = k != 0 && key(&records[k - 1]) == key(&records[i]);
        if !twice {
            if k != i {
                records[k] = records[i];
            }
            k += 1;
        }
        i += 1;
    }
    t.set_omgs_count(k as u32);
}

/// The record's bytes between the masked ranges and the vector triples, each run only where it differs,
/// then each vector by its size; -1 when a run crosses a vector (the layout is not the one read).
fn write_with(o: Address, r: &OmgsRecord, layout: &Layout) -> c_int {
    let mut changed = 0;
    let mut at = OMGS_FROM;
    loop {
        let (mut next, mut len) = (OMGS_SIZE, 0usize);
        for &(m, l) in layout.masks() {
            if m >= at && m < next {
                (next, len) = (m, l);
            }
        }
        for &v in &layout.vectors {
            if v >= at && v < next {
                (next, len) = (v, TRIPLE);
            }
        }
        if next > at {
            if layout.in_vector(at, next - at) {
                return -1;
            }
            changed |= c_api::poke(o.offset(at), &r.data[at - OMGS_FROM..next - OMGS_FROM]);
        }
        if next >= OMGS_SIZE {
            break;
        }
        at = next + len;
    }
    for &v in &layout.vectors {
        changed |= omgs_vector(o, r, v);
    }
    changed
}

/// C's join_omgs_write over C's tables as they stand: 1 written, 0 equal, -1 a layout not the one read.
pub fn omgs_write(o: Address, r: &OmgsRecord) -> c_int {
    write_with(o, r, &Layout::read())
}

/// The OMGS admission (native_gate_join_omgs): every session record written into the joiner's controller of
/// the same ship and which; no controller or another layout counts as missing (C's join_admit_omgs).
pub fn admit_omgs(s: Tables, mine: Tables) {
    let counters = [&c_api::omgs_written, &c_api::omgs_equal, &c_api::omgs_missing, &c_api::omgs_vec_cleared];
    let vectors = [&c_api::omgs_vec_equal, &c_api::omgs_vec_kept, &c_api::omgs_vec_differs];
    for counter in counters.into_iter().chain(vectors) {
        counter.set(0);
    }
    if c_api::omgs_on.get() == 0 {
        return;
    }
    omgs_masks();
    let layout = Layout::read();
    for r in s.omgs() {
        let object = c_api::object(c_api::runtime_of(mine, r.portable));
        let agent = if object.is_null() { Address::NULL } else { agent_state::nav_agent(object) };
        let Some(o) = omgs_object(agent, r.which) else {
            add(&c_api::omgs_missing);
            continue;
        };
        add(match write_with(o, r, &layout) {
            w if w < 0 => &c_api::omgs_missing,
            0 => &c_api::omgs_equal,
            _ => &c_api::omgs_written,
        });
    }
}
