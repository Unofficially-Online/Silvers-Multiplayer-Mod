//! The joiner's admission of the MD heap (main thread): the joiner's heap entries keyed, paired with the session's
//! by key (within one key in (time, seq) order), the session's time, sequence and activation put on each pair,
//! the unpaired ones counted by the first key part that differs and sampled as rows; the heap rewritten with the
//! pairs only, sorted by (time, seq). A strict joiner refuses a heap that differs.
use x4::Address;
use x4::Row;
use x4::data::{cue, md_scheduler};

use super::c_api::{
    self, Count, Engine, ROW_SIDE, WHY_CAPTURE, WHY_MISMATCH, note_record, reader, rx_bump, rx_count,
};
use super::cues_name::{cue_key, static_path};
use super::keys_cache::{append, keys_reset, vector_index};
use super::state::STATE;
use super::tables_heap::HeapTable;
use super::types::{MdRecord, ROOTS};

/// The bytes of one MD heap entry: time (f64), sequence (u32), kind (u32), cue (pointer).
const ENTRY_BYTES: usize = 24;

/// An entry's sequence field.
const ENTRY_SEQ: usize = 8;

/// An entry's kind field.
const ENTRY_KIND: usize = 12;

/// An entry's cue field.
const ENTRY_CUE: usize = 16;

/// The heap's end pointer after its begin pointer.
const HEAP_END: usize = 8;

/// The relative difference within which a loaded activation is the session's (the save rounds a cue's time to six
/// significant digits).
const ACTIVATION_ROUNDING: f64 = 5.0001e-6;

/// The sub-cue slots a detail row names at most.
const DETAIL_SLOTS: usize = 16;

/// A sub-cue slot that is not in its parent's list (C's 9999u).
const SLOT_ABSENT: u32 = 9999;

/// The creator index of a root without a creator (C's -3).
const INDEX_NO_CREATOR: i64 = -3;

/// The text of a path that cannot be read (C's "?").
const UNKNOWN: &str = "?";

/// One of the joiner's heap entries at the admission (C's join_md_live): its key (time and seq zeroed for the
/// pairing), the entry as loaded and whether it was paired.
#[derive(Clone, Copy, Default)]
struct MdLive {
    /// The entry's key.
    key: MdRecord,
    /// The entry's 24 bytes.
    entry: [u8; ENTRY_BYTES],
    /// 1: paired with a session entry.
    paired: u32,
    /// Padding to the record's 8-byte alignment.
    pad: u32,
}

x4::plain_struct!(MdLive { key, entry, paired, pad });

impl MdLive {
    /// The entry's time.
    fn time(&self) -> f64 {
        f64::from_ne_bytes(self.entry[..ENTRY_SEQ].try_into().expect("md entry time"))
    }

    /// The entry's sequence.
    fn seq(&self) -> u32 {
        u32::from_ne_bytes(self.entry[ENTRY_SEQ..ENTRY_KIND].try_into().expect("md entry seq"))
    }

    /// The entry's cue.
    fn cue(&self) -> usize {
        usize::from_ne_bytes(self.entry[ENTRY_CUE..].try_into().expect("md entry cue"))
    }
}

/// C's join_md_order: by time (as a double), then sequence.
fn md_order(x: &MdRecord, y: &MdRecord) -> i32 {
    let s = f64::from_bits(x.time);
    let t = f64::from_bits(y.time);
    if s != t {
        return if s < t { -1 } else { 1 };
    }
    if x.seq < y.seq { -1 } else { i32::from(x.seq > y.seq) }
}

/// C's join_md_keycmp: by name, root, ordinal, kind, state (not the activation: the save rounds it, the admission
/// restores it).
fn md_keycmp(x: &MdRecord, y: &MdRecord) -> i32 {
    if x.name != y.name {
        return if x.name < y.name { -1 } else { 1 };
    }
    if x.root != y.root {
        return if x.root < y.root { -1 } else { 1 };
    }
    if x.ordinal != y.ordinal {
        return if x.ordinal < y.ordinal { -1 } else { 1 };
    }
    if x.kind != y.kind {
        return if x.kind < y.kind { -1 } else { 1 };
    }
    if x.state != y.state {
        return if x.state < y.state { -1 } else { 1 };
    }
    0
}

/// C's join_md_keysort: by key, then (time, seq).
fn md_keysort(x: &MdRecord, y: &MdRecord) -> i32 {
    let c = md_keycmp(x, y);
    if c != 0 {
        return c;
    }
    md_order(x, y)
}

/// C's join_md_prefix: the first `fields` key parts (1 name, 2 + root, 3 + ordinal) of two keys.
fn md_prefix(x: &MdRecord, y: &MdRecord, fields: u32) -> i32 {
    if x.name != y.name {
        return if x.name < y.name { -1 } else { 1 };
    }
    if fields > 1 && x.root != y.root {
        return if x.root < y.root { -1 } else { 1 };
    }
    if fields > 2 && x.ordinal != y.ordinal {
        return if x.ordinal < y.ordinal { -1 } else { 1 };
    }
    0
}

/// C's join_md_live_has: whether a joiner entry shares the first `fields` key parts with `k` (binary search).
fn live_has(live: &[MdLive], k: &MdRecord, fields: u32) -> bool {
    let mut lo: u32 = 0;
    let mut hi = live.len() as u32;
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        let c = md_prefix(&live[mid as usize].key, k, fields);
        if c == 0 {
            return true;
        }
        if c < 0 {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    false
}

/// C's join_activation_close: a loaded activation within the save's rounding of the session's.
fn activation_close(loaded: f64, session: f64) -> bool {
    loaded.is_finite()
        && session.is_finite()
        && (loaded - session).abs() <= ACTIVATION_ROUNDING * session.abs()
}

/// The text before a C string's 0.
fn text_of(bytes: &[u8]) -> &[u8] {
    &bytes[..bytes.iter().position(|&b| b == 0).unwrap_or(bytes.len())]
}

/// `text` written over `out` (C's snprintf(out, cap, "%s", text)).
fn text_set(out: &mut [u8], text: &str) {
    Row::begin(out).append_text(text);
}

/// The admission refused with a fixed detail.
fn fail(why: u32, detail: &str) -> bool {
    c_api::fail_rx(why, |row| {
        row.append_text(detail);
    })
}

/// C's join_cue_detail: a joiner cue's key parts for the logs into `out` (pointer values included; never in a
/// package).
pub fn cue_detail(e: Engine, cue_at: usize, out: &mut [u8]) {
    // The static path; an instance's root creator ("inst:" when the creator is an instance), the root's index
    // among the creator's created entries and the list's length, the sub-cue slots from the root down.
    let field = |at: usize, offset: usize| reader().read::<usize>(Address::new(at).offset(offset));
    let Some(def) = field(cue_at, cue::DEFINITION).filter(|&d| d != 0) else {
        Row::begin(out).append_text("path=? cue=").append_hex_u64(cue_at as u64);
        return;
    };
    let mut path = [0u8; 160];
    if static_path(e, def, Some(&mut path[..])).is_none() {
        text_set(&mut path, UNKNOWN);
    }
    let root = if def == cue_at { None } else { field(cue_at, cue::ROOT).filter(|&r| r != 0) };
    let Some(root) = root else {
        Row::begin(out)
            .append_text("path=")
            .append_chars(text_of(&path))
            .append_text(" cue=")
            .append_hex_u64(cue_at as u64)
            .append_text(if def == cue_at { "" } else { " root=?" });
        return;
    };
    let mut path_slots = [0u32; DETAIL_SLOTS];
    let mut depth = 0usize;
    let mut cur = cue_at;
    while cur != root && depth < DETAIL_SLOTS {
        let Some(parent) = field(cur, cue::PARENT).filter(|&p| p != 0) else {
            break;
        };
        let (slot, _) = vector_index(parent + cue::SUB_CUES, cur, false);
        path_slots[depth] = if slot < 0 { SLOT_ABSENT } else { slot as u32 };
        depth += 1;
        cur = parent;
    }
    let mut slots = [0u8; 64];
    let mut used = 0usize;
    for &slot in path_slots[..depth].iter().rev() {
        let mut part = [0u8; 16];
        let mut row = Row::begin(&mut part);
        row.append_text(if used != 0 { "." } else { "" }).append_uint(slot);
        let n = row.len();
        used = append(&mut slots, used, &part[..n]);
    }
    let mut count: u32 = 0;
    let mut index = INDEX_NO_CREATOR;
    let mut cpath = [0u8; 160];
    let mut creator: usize = 0;
    let mut cdef: usize = 0;
    if let Some(found) = field(root, cue::CREATOR) {
        creator = found;
    }
    if creator != 0 {
        (index, count) = vector_index(creator + cue::CREATED_INSTANCES, root, true);
        let found = field(creator, cue::DEFINITION);
        cdef = found.unwrap_or(0);
        if found.is_none() || cdef == 0 || static_path(e, cdef, Some(&mut cpath[..])).is_none() {
            text_set(&mut cpath, UNKNOWN);
        }
    }
    let instance = creator != 0 && cdef != 0 && cdef != creator;
    Row::begin(out)
        .append_text("path=")
        .append_chars(text_of(&path))
        .append_text(" cue=")
        .append_hex_u64(cue_at as u64)
        .append_text(" root_cue=")
        .append_hex_u64(root as u64)
        .append_text(" creator=")
        .append_text(if instance { "inst:" } else { "" })
        .append_chars(if creator != 0 { text_of(&cpath) } else { &b"none"[..] })
        .append_text(" index=")
        .append_i64(index)
        .append_text("/")
        .append_uint(count)
        .append_text(" slots=")
        .append_chars(if depth != 0 { text_of(&slots) } else { &b"-"[..] });
}

/// C's join_name_text: a session record's static path: a joiner static cue with that path key, if the key cache
/// holds one; "?" otherwise.
fn name_text(e: Engine, name: u64, out: &mut [u8]) {
    text_set(out, UNKNOWN);
    for i in 0..ROOTS {
        let known = STATE.statics.at(i);
        if known.at != 0 && known.key == name {
            if static_path(e, known.at, Some(&mut *out)) != Some(name) {
                text_set(out, UNKNOWN);
            }
            return;
        }
    }
}

/// C's join_admit_md: the MD heap paired with the session's and rewritten. False with join_rx's refusal set
/// (unreadable heap, a cue without a key, no memory; strict and different).
pub fn admit_md(e: Engine) -> bool {
    let strict = c_api::rx_strict();
    let heap = e.scheduler().offset(md_scheduler::HEAP);
    let Some(begin) = reader().read::<usize>(heap) else {
        return fail(WHY_CAPTURE, "md_heap");
    };
    let Some(end) = reader().read::<usize>(heap.offset(HEAP_END)) else {
        return fail(WHY_CAPTURE, "md_heap");
    };
    if end < begin || (end - begin) % ENTRY_BYTES != 0 {
        return fail(WHY_CAPTURE, "md_heap");
    }
    let n = ((end - begin) / ENTRY_BYTES) as u32;
    let Some(mut live) = HeapTable::<MdLive>::with_room(n as usize) else {
        return fail(WHY_CAPTURE, "memory");
    };
    keys_reset();
    if !live_read(e, begin, n, &mut live) {
        return false;
    }
    let session = c_api::rx_tables().md();
    let (Some(mut want), Some(mut taken)) =
        (HeapTable::copy_of(session), HeapTable::<u8>::zeroed(session.len()))
    else {
        keys_reset();
        return fail(WHY_CAPTURE, "memory");
    };
    want.sort(md_keysort);
    live.with_mut(|all| {
        for entry in all.iter_mut() {
            entry.key.time = 0;
            entry.key.seq = 0;
        }
    });
    live.sort(|a, b| md_keysort(&a.key, &b.key));
    live.with_mut(|l| want.with(|w| taken.with_mut(|t| pair_entries(l, w, t))));
    live.with(|l| want.with(|w| taken.with(|t| diff_count(l, w, t))));
    live.with(|l| want.with(|w| taken.with(|t| sample_rows(e, l, w, t))));
    keys_reset();
    drop(taken);
    let far = rx_count(Count::MdActivationFar) != 0;
    let extra = rx_count(Count::MdExtra) != 0;
    let missing = rx_count(Count::MdMissing) != 0;
    if strict && (extra || missing || rx_count(Count::MdAmbiguous) != 0 || far) {
        let why = if far && !extra && !missing { "md_activation_far" } else { "md_heap_differs" };
        return fail(WHY_MISMATCH, why);
    }
    live.with(|l| heap_write(e, begin, l))
}

/// Each unpaired session entry counted by the first key part the joiner has no counterpart for: name (no such
/// static cue on the heap), root (the cue's root instance), ordinal (its sub-cue slots), else kind or state.
fn diff_count(live: &[MdLive], want: &[MdRecord], taken: &[u8]) {
    for (wanted, _) in want.iter().zip(taken).filter(|(_, taken)| **taken == 0) {
        let part = if !live_has(live, wanted, 1) {
            0
        } else if !live_has(live, wanted, 2) {
            1
        } else if !live_has(live, wanted, 3) {
            2
        } else {
            3
        };
        rx_bump(Count::MdDiff(part));
    }
}

/// The joiner's heap entries at `begin` keyed into `live` (cancelled entries, without a cue, left out); false with
/// the refusal set when a cue has no key (its entry's fields in front of the note).
fn live_read(e: Engine, begin: usize, n: u32, live: &mut HeapTable<MdLive>) -> bool {
    for i in 0..n {
        let entry = Address::new(begin + i as usize * ENTRY_BYTES);
        let cue_at = entry.offset(ENTRY_CUE).load_plain::<usize>();
        if cue_at == 0 {
            continue;
        }
        let mut one = MdLive { entry: entry.load_plain::<[u8; ENTRY_BYTES]>(), ..MdLive::default() };
        one.key.kind = entry.offset(ENTRY_KIND).load_plain::<u32>();
        if !cue_key(e, cue_at, &mut one.key) {
            let time = entry.load_plain::<f64>();
            let seq = entry.offset(ENTRY_SEQ).load_plain::<u32>();
            note_record(|row| {
                row.append_text("md#")
                    .append_uint(i)
                    .append_text(",kind=")
                    .append_uint(one.key.kind)
                    .append_text(",seq=")
                    .append_uint(seq)
                    .append_text(",time=")
                    .append_general(time, 17)
                    .append_text(",cue=")
                    .append_hex_u64(cue_at as u64);
            });
            let mut why = [0u8; 320];
            Row::begin(&mut why).append_text("cue_key:").append_chars(c_api::fault_text());
            keys_reset();
            return c_api::fail_rx(WHY_CAPTURE, |row| {
                row.append_chars(text_of(&why));
            });
        }
        live.push(one);
    }
    true
}

/// Pair by key (both sorted; within one key the captured entries in (time, seq) order): the session's time,
/// sequence and activation put on each pair (the activation into the cue too); md_* counted.
fn pair_entries(live: &mut [MdLive], want: &[MdRecord], taken: &mut [u8]) {
    let (m, nmd) = (live.len(), want.len());
    let (mut i, mut j) = (0usize, 0usize);
    while i < m || j < nmd {
        let c = if i == m {
            1
        } else if j == nmd {
            -1
        } else {
            md_keycmp(&live[i].key, &want[j])
        };
        if c < 0 {
            rx_bump(Count::MdExtra);
            i += 1;
            continue;
        }
        if c > 0 {
            rx_bump(Count::MdMissing);
            j += 1;
            continue;
        }
        if j + 1 < nmd && md_keycmp(&want[j], &want[j + 1]) == 0 && want[j].time != want[j + 1].time {
            rx_bump(Count::MdAmbiguous);
        }
        let one = &mut live[i];
        one.entry[..ENTRY_SEQ].copy_from_slice(&want[j].time.to_ne_bytes());
        one.entry[ENTRY_SEQ..ENTRY_KIND].copy_from_slice(&want[j].seq.to_ne_bytes());
        one.key.time = want[j].time;
        one.key.seq = want[j].seq;
        if one.key.activation != want[j].activation {
            let cue_at = one.cue();
            if activation_close(f64::from_bits(one.key.activation), f64::from_bits(want[j].activation)) {
                rx_bump(Count::MdActivationFixed);
            } else {
                rx_bump(Count::MdActivationFar);
            }
            Address::new(cue_at).offset(cue::ACTIVATION).store_plain::<u64>(want[j].activation);
            one.key.activation = want[j].activation;
        }
        one.paired = 1;
        taken[j] = 1;
        rx_bump(Count::MdApplied);
        i += 1;
        j += 1;
    }
}

/// Samples with every key part: the first unpaired entries of each side in key order; both lists are sorted by
/// name, so the same names come first when a key part differs for many.
fn sample_rows(e: Engine, live: &[MdLive], want: &[MdRecord], taken: &[u8]) {
    let mut rows = 0u32;
    for (r, _) in want.iter().zip(taken).filter(|(_, taken)| **taken == 0) {
        if rows >= ROW_SIDE {
            break;
        }
        let mut text = [0u8; 160];
        name_text(e, r.name, &mut text);
        c_api::row_add(|row| {
            row.append_text("md side=session name=")
                .append_hex64(r.name)
                .append_text(" root=")
                .append_hex64(r.root)
                .append_text(" ordinal=")
                .append_hex_digits(r.ordinal, 8)
                .append_text(" kind=")
                .append_uint(r.kind)
                .append_text(" state=")
                .append_uint(r.state)
                .append_text(" activation=")
                .append_general(f64::from_bits(r.activation), 17)
                .append_text(" time=")
                .append_general(f64::from_bits(r.time), 17)
                .append_text(" seq=")
                .append_uint(r.seq)
                .append_text(" path=")
                .append_chars(text_of(&text));
        });
        rows += 1;
    }
    rows = 0;
    for one in live.iter().filter(|one| one.paired == 0) {
        if rows >= ROW_SIDE {
            break;
        }
        let r = &one.key;
        let mut detail = [0u8; 300];
        cue_detail(e, one.cue(), &mut detail);
        c_api::row_add(|row| {
            row.append_text("md side=joiner name=")
                .append_hex64(r.name)
                .append_text(" root=")
                .append_hex64(r.root)
                .append_text(" ordinal=")
                .append_hex_digits(r.ordinal, 8)
                .append_text(" kind=")
                .append_uint(r.kind)
                .append_text(" state=")
                .append_uint(r.state)
                .append_text(" activation=")
                .append_general(f64::from_bits(r.activation), 17)
                .append_text(" time=")
                .append_general(one.time(), 17)
                .append_text(" seq=")
                .append_uint(one.seq())
                .append_text(" ")
                .append_chars(text_of(&detail));
        });
        rows += 1;
    }
}

/// The heap rewritten with the paired entries sorted by (time, seq), its end and X4's MD sequence counter set;
/// false with the refusal set when no memory is left.
fn heap_write(e: Engine, begin: usize, live: &[MdLive]) -> bool {
    // A sorted array is a valid min-heap. Cancelled entries are gone, and in report mode the joiner's unpaired
    // entries too (md_dropped): cues X4 instantiates on every load, which the session ran at its own load long
    // before T (the rows still name each one).
    let Some(mut order) = HeapTable::<MdRecord>::with_room(live.len()) else {
        return fail(WHY_CAPTURE, "memory");
    };
    for (k, one) in live.iter().enumerate() {
        if one.paired == 0 {
            rx_bump(Count::MdDropped);
            continue;
        }
        let time = one.time().to_bits();
        order.push(MdRecord { time, seq: one.seq(), name: k as u64, ..MdRecord::default() });
    }
    order.sort(md_order);
    order.with(|kept| {
        for (k, record) in kept.iter().enumerate() {
            Address::new(begin + k * ENTRY_BYTES)
                .store_plain::<[u8; ENTRY_BYTES]>(live[record.name as usize].entry);
        }
    });
    let heap = e.scheduler().offset(md_scheduler::HEAP);
    heap.offset(HEAP_END).store_plain::<usize>(begin + order.count() * ENTRY_BYTES);
    e.md_sequence().store_plain::<u32>(c_api::rx_tables().gate_md_seq());
    true
}
