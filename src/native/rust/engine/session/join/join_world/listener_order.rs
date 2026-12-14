//! The join's saver of the order of a source's script listeners (session/join/join_world/capture/listeners_1.h,
//! LSTN). DeliverEvent hands an event to a source's listeners of its type in registration order; the session
//! built that order over time, the joiner's load registers every script's listeners anew in its own order. The
//! capture records every listener vector of a keyed source with at least two keyed script listeners, each
//! listener by kind, owner and script; the admission keys the joiner's vector the same way and writes the
//! listeners both sides key alike into the session's relative order, in the slots they hold. Every X4 read goes
//! through the join's reader. Kept C, reached by import: the switch and every counter (the JOIN status row and
//! the tests read them by name), the scratch arrays (static as C's: worker stacks are small), the engine
//! (join_lstn_engine, session/join), join_poke, join_object.
use x4::Address;
use x4::c::*;

use super::c_api::{self, JoinEngine, LstnScratch, Tables};
use super::listener_key::listener_key;
use super::records::LstnRecord;
use super::x4_needs::{LSTN_ENTRY, LSTN_TABLE};

/// The most entries of a listener table read (a bound of the join's, not X4's).
const TABLE_ENTRIES: usize = 1024;
/// The most listeners of one vector read (C's JOIN_LSTN_MAX; the join's bound).
pub const LSTN_MAX: u32 = 1024;
/// A record whose listener has no kind or no owner (C's JOIN_LSTN_UNMAPPED).
pub const LSTN_UNMAPPED: u32 = 1;

/// `counter` one higher.
fn add(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// Two pointer-sized words at `at` in one read of 16 bytes; None on a read failure.
fn pair(at: Address) -> Option<[usize; 2]> {
    let mut bytes = [0u8; 16];
    if !c_api::reader().read_into(at, &mut bytes) {
        return None;
    }
    let word = |k: usize| usize::from_le_bytes(bytes[8 * k..8 * k + 8].try_into().unwrap_or([0; 8]));
    Some([word(0), word(1)])
}

/// An object's listener table bounds; None without one or on a broken table (C's join_lstn_table).
pub fn lstn_table(object: Address) -> Option<[usize; 2]> {
    let table = c_api::reader().read::<usize>(object.offset(LSTN_TABLE)).filter(|t| *t != 0)?;
    let v = pair(Address::new(table))?;
    let span = v[1].checked_sub(v[0])?;
    (span % LSTN_ENTRY == 0 && span / LSTN_ENTRY <= TABLE_ENTRIES).then_some(v)
}

/// A table entry's event type and its listener vector bounds; None when unread (C's join_lstn_entry).
pub fn lstn_entry(entry: usize) -> Option<(u32, [usize; 2])> {
    let kind = c_api::reader().read::<u32>(Address::new(entry))?;
    let lv = pair(Address::new(entry).offset(8))?;
    let span = lv[1].checked_sub(lv[0])?;
    ((span & 7) == 0 && span / 8 <= LSTN_MAX as usize).then_some((kind, lv))
}

/// A listener's kind, owner and script under `engine`.
fn key(engine: *const JoinEngine, listener: Address) -> (c_uint, u64, u64) {
    let (mut owner, mut script) = (0u64, 0u64);
    let kind = listener_key(engine, listener, &mut owner, &mut script);
    (kind, owner, script)
}

/// LSTN records' order: by source, type, then index (C's join_lstn_cmp).
pub fn lstn_order(a: &LstnRecord, b: &LstnRecord) -> i32 {
    (a.source, a.event, a.index).cmp(&(b.source, b.event, b.index)) as i32
}

/// The records of one listener vector with at least two keyed script listeners (in C's scratch); None when it
/// has fewer.
fn vector_records(
    engine: *const JoinEngine,
    source: u64,
    event: u32,
    lv: [usize; 2],
) -> Option<&'static [LstnRecord]> {
    let n = (lv[1] - lv[0]) / 8;
    if n < 2 {
        return None;
    }
    let found = c_api::lstn_listeners(lv[0], n)?;
    let records = &mut c_api::lstn_records()[..n];
    let mut script_listeners = 0u32;
    for (index, (listener, r)) in found.iter().zip(records.iter_mut()).enumerate() {
        let (kind, owner, script) = key(engine, *listener);
        let flags = if kind == 0 || owner == 0 { LSTN_UNMAPPED } else { 0 };
        if kind != 0 && kind < 3 && owner != 0 {
            script_listeners += 1;
        }
        *r = LstnRecord { source, owner, script, event, index: index as u32, kind, flags };
    }
    let records: &'static [LstnRecord] = records;
    (script_listeners >= 2).then_some(records)
}

/// LSTN: every listener vector of t's keyed objects with at least two keyed script listeners, sorted by C's
/// qsort; a full table ends the capture unsorted (C's join_capture_lstn).
pub fn capture_lstn(t: Tables) {
    let engine = c_api::lstn_engine();
    let mut cap = 0u32;
    for i in 0..t.id_count() {
        let (runtime, portable) = t.id(i);
        let o = if portable != 0 { c_api::object(runtime) } else { Address::NULL };
        let Some(v) = (if o.is_null() { None } else { lstn_table(o) }) else {
            continue;
        };
        for p in (v[0]..v[1]).step_by(LSTN_ENTRY) {
            let Some((event, lv)) = lstn_entry(p) else {
                continue;
            };
            let Some(records) = vector_records(engine, portable, event, lv) else {
                continue;
            };
            for r in records {
                if !t.push_lstn(&mut cap, r) {
                    return;
                }
            }
        }
    }
    if t.lstn_count() > 1 {
        t.sort_lstn();
    }
}

/// `r` keys as (kind, owner, script) (C's join_lstn_same).
fn same(r: &LstnRecord, kind: c_uint, owner: u64, script: u64) -> bool {
    r.kind == kind && r.owner == owner && r.script == script
}

/// Some session key held twice in the group (C's first duplicate test).
fn session_twice(g: &[LstnRecord]) -> bool {
    g.iter().enumerate().any(|(a, ra)| {
        g[a + 1..].iter().any(|rb| ra.flags == 0 && rb.flags == 0 && same(ra, rb.kind, rb.owner, rb.script))
    })
}

/// The joiner's vector of the group's event type in `o`'s table; None when absent.
fn joiner_vector(o: Address, event: u32) -> Option<[usize; 2]> {
    let v = if o.is_null() { None } else { lstn_table(o) }?;
    let of_event = |p: usize| lstn_entry(p).filter(|(e, _)| *e == event).map(|(_, lv)| lv);
    (v[0]..v[1]).step_by(LSTN_ENTRY).find_map(of_event)
}

/// One (source, type) group of the session's records against the joiner's vector in `o`: None when missing,
/// else the slots written (C's join_lstn_apply).
fn apply(g: &[LstnRecord], o: Address) -> Option<u32> {
    let engine = c_api::lstn_engine();
    let lv = joiner_vector(o, g[0].event)?;
    let n = (lv[1] - lv[0]) / 8;
    if n == 0 {
        return None;
    }
    let found = c_api::lstn_listeners(lv[0], n)?;
    let LstnScratch { keys, at, slots, want } = c_api::lstn_scratch();
    let (keys, at_session) = (&mut keys[..n], &mut at[..n]);
    for ((listener, k), at) in found.iter().zip(keys.iter_mut()).zip(at_session.iter_mut()) {
        let (kind, owner, script) = key(engine, *listener);
        *k = LstnRecord { source: 0, owner, script, event: 0, index: 0, kind, flags: 0 };
        *at = -1;
        if kind != 0 && owner != 0 {
            let hit = g.iter().position(|r| r.flags == 0 && same(r, kind, owner, script));
            *at = hit.map_or(-1, |q| q as c_int);
        }
    }
    if session_twice(g) {
        add(&c_api::lstn_dup);
        return Some(0);
    }
    let Some(ns) = common_slots(g, keys, at_session, slots) else {
        return Some(0);
    };
    let mut w = 0usize;
    for q in 0..g.len() {
        if w >= ns {
            break;
        }
        if let Some(k) = at_session.iter().position(|&a| a == q as c_int) {
            want[w] = found[k];
            w += 1;
        }
    }
    let mut written = 0u32;
    for (&slot, &listener) in slots[..ns].iter().zip(want.iter()) {
        let slot = slot as usize;
        if listener == found[slot] {
            continue;
        }
        if c_api::poke(Address::new(lv[0] + 8 * slot), &listener.value().to_le_bytes()) != 0 {
            written += 1;
        }
    }
    Some(written)
}

/// The common listeners' slots into `slots` and their count, partial groups counted; None when nothing is
/// written (a key twice on the joiner's side, counted dup, or fewer than two in common).
fn common_slots(
    g: &[LstnRecord],
    keys: &[LstnRecord],
    at_session: &[c_int],
    slots: &mut [u32],
) -> Option<usize> {
    let (mut common, mut mapped) = (0u32, 0u32);
    for (k, &at) in at_session.iter().enumerate() {
        if keys[k].kind != 0 && keys[k].owner != 0 {
            mapped += 1;
        }
        if at < 0 {
            continue;
        }
        if at_session[k + 1..].contains(&at) {
            add(&c_api::lstn_dup);
            return None;
        }
        common += 1;
    }
    let session_mapped = g.iter().filter(|r| r.flags == 0).count() as u32;
    if common != session_mapped || common != mapped {
        add(&c_api::lstn_partial);
    }
    if common < 2 {
        return None;
    }
    let mut ns = 0usize;
    for (k, &at) in at_session.iter().enumerate() {
        if at >= 0 {
            slots[ns] = k as u32;
            ns += 1;
        }
    }
    Some(ns)
}

/// The LSTN admission: each (source, type) group of the session's records written into the joiner's vector;
/// groups counted written, equal or missing (C's join_admit_lstn).
pub fn admit_lstn(s: Tables, mine: Tables) {
    let counters = [&c_api::lstn_groups, &c_api::lstn_written, &c_api::lstn_equal, &c_api::lstn_missing];
    for counter in counters.into_iter().chain([&c_api::lstn_partial, &c_api::lstn_dup]) {
        counter.set(0);
    }
    if c_api::lstn_on.get() == 0 {
        return;
    }
    let records = s.lstn();
    let mut i = 0usize;
    while i < records.len() {
        let (source, event) = (records[i].source, records[i].event);
        let j = i + records[i..].iter().take_while(|r| r.source == source && r.event == event).count();
        add(&c_api::lstn_groups);
        match apply(&records[i..j], c_api::object(c_api::runtime_of(mine, source))) {
            None => add(&c_api::lstn_missing),
            Some(0) => add(&c_api::lstn_equal),
            Some(_) => add(&c_api::lstn_written),
        }
        i = j;
    }
}
