//! The joiner's admission of the AI contexts (main thread, MoveWorker idle): its contexts' keys against the
//! session's (unpaired ones as sample rows), the timed wakes emptied through X4's own erase and refilled in the
//! captured order, the wake masks cleared and the two wake vectors refilled in place. Contexts with equal keys are
//! taken in turn. A strict joiner refuses differing contexts and wakes it cannot place.
use x4::crt::CBlock;
use x4::data::{ai_director, ai_script_context, ai_wake_tree, std_vector};
use x4::{Address, CText, Row};

use super::c_api::{
    self, Count, Engine, MAX_RECORDS, ROW_SIDE, WHY_CAPTURE, WHY_MISMATCH, reader, rx_bump, rx_count,
};
use super::contexts_capture::ctx_order;
use super::contexts_list::{ctx_key, ctx_list, note_ctx};
use super::tables_heap::HeapTable;
use super::types::CtxRecord;

/// The bytes between the two wake vectors' heads (one std::vector).
const VECTOR_STRIDE: usize = std_vector::proposed::SIZE as usize;

/// The bytes of one wake-vector slot (a context pointer) and of a context's position in one vector.
const SLOT_BYTES: usize = 8;

/// The text of a name that cannot be read (C's "?").
const UNKNOWN: &str = "?";

/// One of the joiner's contexts (C's join_ctx_slot): its key, its address and how often this pass took it.
#[derive(Clone, Copy, Default)]
struct CtxSlot {
    /// The context's key.
    key: CtxRecord,
    /// The context's address.
    ctx: usize,
    /// How often this pass took it.
    count: u32,
    /// Padding to the record's 8-byte alignment.
    pad: u32,
}

x4::plain_struct!(CtxSlot { key, ctx, count, pad });

/// C's join_ctx_slot_cmp: by the keys.
fn slot_order(a: &CtxSlot, b: &CtxSlot) -> i32 {
    ctx_order(&a.key, &b.key)
}

/// C's join_ctx_find: the first slot with `key` (binary search, then back over equal keys); None when none.
fn ctx_find(slots: &[CtxSlot], key: &CtxRecord) -> Option<usize> {
    let mut lo: u32 = 0;
    let mut hi = slots.len() as u32;
    while lo < hi {
        let mut mid = (lo + hi) / 2;
        let c = ctx_order(&slots[mid as usize].key, key);
        if c == 0 {
            while mid != 0 && ctx_order(&slots[mid as usize - 1].key, key) == 0 {
                mid -= 1;
            }
            return Some(mid as usize);
        }
        if c < 0 {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    None
}

/// C's join_ctx_take: the first context of this key not taken yet in this pass, repeated keys taken in turn; the
/// first one again when every one is taken (more captured entries than contexts: the consistency checks count it).
fn ctx_take(slots: &mut [CtxSlot], key: &CtxRecord) -> Option<usize> {
    let first = ctx_find(slots, key)?;
    let mut s = first;
    while s < slots.len() && ctx_order(&slots[s].key, key) == 0 {
        if slots[s].count == 0 {
            slots[s].count += 1;
            return Some(s);
        }
        s += 1;
    }
    slots[first].count += 1;
    Some(first)
}

/// C's free(list) of the context list's block (None: C's NULL).
fn list_free(list: Option<CBlock<usize>>) {
    if let Some(block) = list {
        block.free();
    }
}

/// A pointer-sized field at `at` + `offset` (None: unreadable).
fn field(at: usize, offset: usize) -> Option<usize> {
    reader().read::<usize>(Address::new(at).offset(offset))
}

/// The text before a C string's 0.
fn text_of(bytes: &[u8]) -> &[u8] {
    &bytes[..bytes.iter().position(|&b| b == 0).unwrap_or(bytes.len())]
}

/// The admission refused for the context list or a context's key: "contexts:" and the refusal note.
fn fail_contexts() -> bool {
    c_api::fail_rx(WHY_CAPTURE, |row| {
        row.append_text("contexts:").append_chars(c_api::fault_text());
    })
}

/// The admission refused with a fixed detail.
fn fail(why: u32, detail: &str) -> bool {
    c_api::fail_rx(why, |row| {
        row.append_text(detail);
    })
}

/// C's join_admit_ai: the contexts paired with the session's, the timed wakes and the wake vectors restored. False
/// with join_rx's refusal set (unreadable list, tree or vectors; no memory; strict and different).
pub fn admit_ai(e: Engine) -> bool {
    let strict = c_api::rx_strict();
    let Some(mut slots) = joiner_slots(e) else {
        return false;
    };
    slots.sort(slot_order);
    slots.with(pair_contexts);
    let ambiguous =
        slots.with(|all| all.windows(2).filter(|pair| ctx_order(&pair[0].key, &pair[1].key) == 0).count());
    for _ in 0..ambiguous {
        rx_bump(Count::CtxAmbiguous);
    }
    if strict && (rx_count(Count::CtxExtra) != 0 || rx_count(Count::CtxMissing) != 0) {
        return fail(WHY_MISMATCH, "contexts_differ");
    }
    let header = e.director().value() + ai_director::proposed::WAKE_TREE;
    if !wakes_erase(e, header) {
        return fail(WHY_CAPTURE, "tree");
    }
    wakes_insert(e, header, &mut slots);
    slots.with_mut(|all| all.iter_mut().for_each(|slot| slot.count = 0));
    slots.with(masks_clear);
    for v in 0..2u32 {
        if !vector_refill(e, v, &mut slots) {
            return fail(WHY_CAPTURE, "vectors");
        }
    }
    let tables = c_api::rx_tables();
    e.director().offset(ai_director::WAKE_VECTOR_INDEX).store_plain::<u32>(tables.gate_vec_index());
    if strict && (rx_count(Count::WakeMissing) != 0 || rx_count(Count::VecMissing) != 0) {
        return fail(WHY_MISMATCH, "wakes_unplaced");
    }
    true
}

/// The joiner's contexts from X4's global list, as the session's capture read them (join_capture_ctx), each with
/// its key; None with the refusal set.
fn joiner_slots(e: Engine) -> Option<HeapTable<CtxSlot>> {
    let Some((list, listed)) = ctx_list(e) else {
        fail_contexts();
        return None;
    };
    let mut slots = HeapTable::empty();
    for p in 0..listed {
        let ctx = list.expect("join context list").at(p as usize);
        let mut s = CtxSlot::default();
        let mut flags: u32 = 0;
        if !ctx_key(e, ctx, &mut s.key, &mut flags) {
            note_ctx(CText::of(c"ctx"), p, ctx);
            list_free(list);
            fail_contexts();
            return None;
        }
        s.ctx = ctx;
        if !slots.grow_push(s) {
            list_free(list);
            fail(WHY_CAPTURE, "memory");
            return None;
        }
    }
    list_free(list);
    Some(slots)
}

/// Context keys: the joiner's multiset against the session's (both sorted); the first unpaired ones of each side
/// as rows; ctx_extra / ctx_missing counted.
fn pair_contexts(slots: &[CtxSlot]) {
    let session = c_api::rx_tables().ctx();
    let n = slots.len();
    let (mut i, mut j) = (0usize, 0usize);
    let (mut extra_rows, mut missing_rows) = (0u32, 0u32);
    while i < n || j < session.len() {
        let c = if i == n {
            1
        } else if j == session.len() {
            -1
        } else {
            ctx_order(&slots[i].key, &session[j])
        };
        if c == 0 {
            i += 1;
            j += 1;
            continue;
        }
        let sample = if c < 0 {
            extra_rows += 1;
            extra_rows - 1 < ROW_SIDE
        } else {
            missing_rows += 1;
            missing_rows - 1 < ROW_SIDE
        };
        if sample {
            if c < 0 {
                joiner_row(slots, i);
            } else {
                session_row(slots, &session[j]);
            }
        }
        if c < 0 {
            rx_bump(Count::CtxExtra);
            i += 1;
        } else {
            rx_bump(Count::CtxMissing);
            j += 1;
        }
    }
}

/// A context's script name for a row: `ctx`'s, or (without one) the first joiner context's with the same script
/// key, a name for the hash; "?" when none or unreadable.
fn script_name_of(slots: &[CtxSlot], key: &CtxRecord, ctx: usize, name: &mut [u8; 96]) {
    let mut ctx = ctx;
    if ctx == 0
        && key.script != 0
        && let Some(same) = slots.iter().find(|s| s.key.script == key.script)
    {
        ctx = same.ctx;
    }
    if ctx == 0 || !c_api::script_name(ctx, name) {
        Row::begin(name).append_text(UNKNOWN);
    }
}

/// The sample row of a joiner context the session lacks (with its address, entity and the entity's ID).
fn joiner_row(slots: &[CtxSlot], i: usize) {
    let k = slots[i].key;
    let ctx = slots[i].ctx;
    let mut name = [0u8; 96];
    script_name_of(slots, &k, ctx, &mut name);
    let mut entity: usize = 0;
    let mut runtime: u64 = 0;
    if let Some(read) = field(ctx, ai_script_context::ENTITY) {
        entity = read;
        if entity != 0 {
            runtime = reader().read::<u64>(Address::new(entity).offset(8)).unwrap_or(runtime);
        }
    }
    c_api::row_add(|row| {
        row.append_text("ctx side=joiner class=")
            .append_uint(k.klass)
            .append_text(" owner=")
            .append_hex64(k.owner)
            .append_text(" script=")
            .append_hex64(k.script)
            .append_text(" version=")
            .append_uint(k.version)
            .append_text(" name=")
            .append_chars(text_of(&name))
            .append_text(" ctx=")
            .append_hex_u64(ctx as u64)
            .append_text(" entity=")
            .append_hex_u64(entity as u64)
            .append_text(" entity_id=")
            .append_hex_u64(runtime);
    });
}

/// The sample row of a session context the joiner lacks.
fn session_row(slots: &[CtxSlot], k: &CtxRecord) {
    let mut name = [0u8; 96];
    script_name_of(slots, k, 0, &mut name);
    c_api::row_add(|row| {
        row.append_text("ctx side=session class=")
            .append_uint(k.klass)
            .append_text(" owner=")
            .append_hex64(k.owner)
            .append_text(" script=")
            .append_hex64(k.script)
            .append_text(" version=")
            .append_uint(k.version)
            .append_text(" name=")
            .append_chars(text_of(&name));
    });
}

/// Timed wakes: the joiner's tree emptied through X4's erase (at most JOIN_MAX_RECORDS nodes), each context's own
/// due, reason and node reset; false when the tree cannot be read.
fn wakes_erase(e: Engine, header: usize) -> bool {
    for _ in 0..MAX_RECORDS {
        let Some(node) = field(header, ai_wake_tree::proposed::LEFTMOST.offset) else {
            return false;
        };
        if node == 0 || node == header {
            break;
        }
        let Some(ctx) = field(node, ai_wake_tree::proposed::NODE_CONTEXT.offset) else {
            return false;
        };
        e.tree_erase(header, node);
        if ctx != 0 {
            let at = Address::new(ctx);
            at.offset(ai_script_context::WAKE_TIME).store_plain::<f64>(-1.0);
            at.offset(ai_script_context::WAKE_REASON).store_plain::<u32>(0);
            at.offset(ai_script_context::WAKE_NODE).store_plain::<usize>(header);
        }
        rx_bump(Count::WakeErased);
    }
    true
}

/// The session's timed wakes into the tree in the captured order, each on the next context of its key (repeated
/// keys: counted ambiguous before); the context's node, due and reason set.
fn wakes_insert(e: Engine, header: usize, slots: &mut HeapTable<CtxSlot>) {
    for w in c_api::rx_tables().wake() {
        let key = CtxRecord { owner: w.owner, script: w.script, klass: w.klass, version: w.version };
        let Some(ctx) = slots.with_mut(|all| ctx_take(all, &key).map(|s| all[s].ctx)) else {
            rx_bump(Count::WakeMissing);
            continue;
        };
        let node = e.tree_insert(header, f64::from_bits(w.due), ctx);
        let at = Address::new(ctx);
        at.offset(ai_script_context::WAKE_NODE).store_plain::<usize>(node);
        at.offset(ai_script_context::WAKE_TIME).store_plain::<u64>(w.due);
        at.offset(ai_script_context::WAKE_REASON).store_plain::<u32>(w.reason);
        rx_bump(Count::WakeApplied);
    }
}

/// Wake masks: none outside the wake vectors, as on the session (the session's queued contexts get theirs back in
/// the vectors).
fn masks_clear(slots: &[CtxSlot]) {
    // A context keeps its mask set until Move runs it and asks for no second place in a vector while it is set, so
    // a context queued in the boot would never queue again.
    for slot in slots {
        let mask = Address::new(slot.ctx).offset(ai_script_context::WAKE_MASK);
        if reader().read::<u32>(mask).is_some_and(|m| m != 0) {
            mask.store_plain::<u32>(0);
            rx_bump(Count::MaskCleared);
        }
    }
}

/// Wake vector `v`: every slot emptied (its context's position -1), then the session's entries of this vector in
/// the captured order, in place; false when the vector's bounds cannot be read.
fn vector_refill(e: Engine, v: u32, slots: &mut HeapTable<CtxSlot>) -> bool {
    let vector = e.director().offset(ai_director::WAKE_VECTORS + v as usize * VECTOR_STRIDE);
    let Some(begin) = reader().read::<usize>(vector.offset(std_vector::proposed::BEGIN)) else {
        return false;
    };
    let Some(end) = reader().read::<usize>(vector.offset(std_vector::proposed::END)) else {
        return false;
    };
    if end < begin {
        return false;
    }
    let position = ai_script_context::WAKE_POSITIONS + v as usize * SLOT_BYTES;
    let size = ((end - begin) / SLOT_BYTES) as u64;
    for p in 0..size {
        let slot = Address::new(begin + p as usize * SLOT_BYTES);
        let ctx = slot.load_plain::<usize>();
        if ctx != 0 {
            Address::new(ctx).offset(position).store_plain::<i64>(-1);
        }
        slot.store_plain::<usize>(0);
    }
    let mut used: u64 = 0;
    for r in c_api::rx_tables().vec() {
        if r.vector != v {
            continue;
        }
        let key = CtxRecord { owner: r.owner, script: r.script, klass: r.klass, version: r.version };
        if used >= size {
            rx_bump(Count::VecMissing);
            continue;
        }
        let Some(taken) = slots.with_mut(|all| ctx_take(all, &key).map(|s| all[s].ctx)) else {
            rx_bump(Count::VecMissing);
            continue;
        };
        let ctx = Address::new(taken);
        Address::new(begin + used as usize * SLOT_BYTES).store_plain::<usize>(taken);
        ctx.offset(position).store_plain::<i64>(used as i64);
        ctx.offset(ai_script_context::WAKE_MASK).store_plain::<u32>(r.mask);
        used += 1;
        rx_bump(Count::VecApplied);
    }
    true
}
