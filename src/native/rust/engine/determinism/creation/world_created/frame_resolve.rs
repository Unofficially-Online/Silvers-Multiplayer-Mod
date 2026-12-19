//! The gate boundary: classify the frame's creations, retire the gone, resolve parents first and give IDs (C's
//! world_created/resolve.h).
use x4::{Address, Ordering, image, mem};

use super::c_api::{self, Finder};
use super::ids_compute::{fold, key_at, make_id};
use super::live_find::{find_id, find_runtime, live_add, live_remove, map_slot};
use super::reads_guard::{connection_of, macro_of, read_address, read_u64};
use super::state::STATE;
use super::types::{
    CLASS_CACHE, COMPONENT_CLASS, Candidate, ClassEntry, KIND_COMPONENT, KIND_EXCLUDED, KIND_OTHER, LOG,
    MACRO_NAME, MapSlot, ORPHAN, ROW_ASSIGN, ROW_FOREIGN, ROW_RETIRE, RowRecord, SALTS, SWEEP_BATCH,
    THREAD_MAIN, THREAD_MOVEWORKER, TICK_LIMIT,
};

/// A failure: the stage named, counted; the gate stops (C's created_fail, answering 0).
pub fn fail(stage: x4::CText) -> bool {
    STATE.stage.set(stage);
    c_api::failures_bump();
    false
}

/// The kind of a vtable's objects, cached (C's created_classify).
pub fn classify(vtable: usize) -> u32 {
    let mut slot = super::ids_compute::home(vtable as u64, CLASS_CACHE);
    for _ in 0..CLASS_CACHE {
        let entry = STATE.classes.at(slot);
        if entry.vtable == vtable {
            return entry.kind;
        }
        if entry.vtable == 0 {
            break;
        }
        slot = (slot + 1) & (CLASS_CACHE - 1);
    }
    let mut kind = KIND_OTHER;
    if let Some(words) = c_api::class_words(vtable).filter(|words| c_api::class_has(words, COMPONENT_CLASS)) {
        kind = KIND_COMPONENT;
        for class in c_api::excluded_classes() {
            if c_api::class_has(&words, class) {
                kind = KIND_EXCLUDED;
            }
        }
    }
    if STATE.classes.at(slot).vtable == 0 {
        STATE.classes.set_at(slot, ClassEntry { vtable, kind, pad: [0; 4] });
    }
    kind
}

/// The vtable's RVA as the type of its objects; u32::MAX outside the image (C's CREATED_TYPE_OF).
fn type_of(vtable: usize) -> u32 {
    let rva = image::rva900_of(Address::new(vtable));
    if vtable >= image::address(0).value() && rva < x4::data::image::rva::END as usize {
        rva as u32
    } else {
        u32::MAX
    }
}

/// The object `runtime` names, when it is present and still carries that ID (C's created_present).
pub fn present(finder: &Finder, runtime: u64) -> (bool, Address) {
    let object = finder.find(runtime);
    let ok = !object.is_null() && read_u64(object.offset(8)) == Some(runtime);
    (ok, object)
}

/// Append a row to the ring when rows are armed (C's created_row).
#[allow(clippy::too_many_arguments)]
pub fn row(
    kind: u32,
    tick: u32,
    id: u64,
    parent: u64,
    r#type: u32,
    ordinal: u32,
    thread: u32,
    object: Address,
) {
    let Some(ring) = STATE.ring.get() else {
        return;
    };
    if STATE.rows_armed.load(Ordering::SeqCst) == 0 {
        return;
    }
    let index = STATE.row_cursor.load(Ordering::SeqCst);
    let mut record =
        RowRecord { id, parent, kind, tick, r#type, ordinal, thread, r#macro: [0; MACRO_NAME], pad: [0; 4] };
    let mut ignored = 0;
    if !object.is_null() && macro_of(object, &mut record.r#macro, &mut ignored) < 0 {
        record.r#macro[..2].copy_from_slice(b"?\0");
    }
    ring.set_at((index as u64 % LOG as u64) as usize, record);
    STATE.row_cursor.store(index + 1, Ordering::SeqCst);
}

/// Retire the live identities whose objects are gone; the live objects are looked up a batch at a time, judged one
/// by one in the table's order (C's created_sweep).
fn sweep(tick: u64, finder: &Finder) {
    let mut i = 0u32;
    while i < STATE.live_count.get() {
        let live = STATE.live.get().expect("created_live");
        let n = ((STATE.live_count.get() - i) as usize).min(SWEEP_BATCH);
        let mut objects = [Address::new(0); SWEEP_BATCH];
        for (j, object) in objects.iter_mut().enumerate().take(n) {
            *object = finder.find(live.at(i as usize + j).runtime);
            if !object.is_null() {
                mem::prefetch(object.offset(8));
            }
        }
        let mut k = 0;
        while k < n {
            let runtime = live.at(i as usize + k).runtime;
            if objects[k].is_null() || read_u64(objects[k].offset(8)) != Some(runtime) {
                break;
            }
            k += 1;
        }
        i += k as u32;
        if k == n {
            continue;
        }
        let created = live.at(i as usize).created;
        fold(tick, created, 2);
        row(ROW_RETIRE, tick as u32, created, 0, 0, 0, 0, Address::new(0));
        STATE.retired.set(STATE.retired.get() + 1);
        live_remove(i);
    }
}

/// The parent's ID of a candidate: Some when resolved, None while the parent waits in this frame (C's
/// created_parent).
fn parent_of(c: &Candidate) -> Option<u64> {
    if c.parent_runtime == 0 {
        return Some(0);
    }
    if c.parent_runtime != u64::MAX {
        let mut id = c_api::world_identity_lookup(c.parent_runtime);
        if id == 0 {
            id = find_runtime(c.parent_runtime);
        }
        if id != 0 {
            return Some(id);
        }
        let parents = STATE.parents.get().expect("created_parents");
        let slot: MapSlot = parents.at(map_slot(parents, c.parent_runtime));
        let candidates = STATE.candidates.get().expect("created_candidates");
        if slot.stamp == STATE.stamp.get() && candidates.at(slot.value as usize).assigned == 0 {
            return None;
        }
    }
    STATE.orphans.set(STATE.orphans.get() + 1);
    Some(ORPHAN)
}

/// Give candidate `position` its ID under `parent`: the key's next ordinal, the first free salt (C's created_give).
fn give(tick: u64, position: usize, parent: u64) -> bool {
    let candidates = STATE.candidates.get().expect("created_candidates");
    let mut c = candidates.at(position);
    let the_key = key_at(parent, c.r#type, c.r#macro, c.slot);
    let ordinals = STATE.ordinals.get().expect("created_ordinals");
    let at = map_slot(ordinals, the_key);
    let mut slot = ordinals.at(at);
    if slot.stamp != STATE.stamp.get() {
        slot = MapSlot { key: the_key, value: 0, stamp: STATE.stamp.get() };
    }
    let ordinal = slot.value;
    slot.value += 1;
    ordinals.set_at(at, slot);
    for salt in 0..SALTS {
        let id = make_id(tick, the_key, ordinal, salt);
        if find_id(id) != 0 {
            STATE.rehash.set(STATE.rehash.get() + 1);
            continue;
        }
        if !live_add(c.runtime, id, tick as u32) {
            return fail(x4::CText::of(c"live_full"));
        }
        c.created = id;
        c.assigned = 1;
        candidates.set_at(position, c);
        STATE.assigned.set(STATE.assigned.get() + 1);
        STATE.last_assigned.set(STATE.last_assigned.get() + 1);
        fold(tick, id, parent ^ (u64::from(c.r#type) << 32) ^ u64::from(ordinal));
        row(
            ROW_ASSIGN,
            tick as u32,
            id,
            parent,
            c.r#type,
            ordinal,
            THREAD_MOVEWORKER,
            Address::new(c.object),
        );
        return true;
    }
    fail(x4::CText::of(c"collision"))
}

/// Judge one note: Some(the candidate) for a MoveWorker's new Component, None after counting why not.
fn candidate_of(tick: u64, runtime: u64, thread: u32, finder: &Finder) -> Option<Candidate> {
    let (ok, object) = present(finder, runtime);
    let vtable = if ok { read_address(object) } else { None };
    let Some(vtable) = vtable else {
        STATE.transient.set(STATE.transient.get() + 1);
        return None;
    };
    let vtable = vtable.value();
    let kind = classify(vtable);
    if kind == KIND_OTHER {
        STATE.other.set(STATE.other.get() + 1);
        return None;
    }
    if kind == KIND_EXCLUDED {
        STATE.excluded.set(STATE.excluded.get() + 1);
        return None;
    }
    if c_api::world_identity_lookup(runtime) != 0 {
        STATE.imported.set(STATE.imported.get() + 1);
        return None;
    }
    if find_runtime(runtime) != 0 {
        STATE.duplicate.set(STATE.duplicate.get() + 1);
        return None;
    }
    let r#type = type_of(vtable);
    if thread != THREAD_MOVEWORKER {
        if thread == THREAD_MAIN {
            STATE.foreign_main.set(STATE.foreign_main.get() + 1);
        } else {
            STATE.foreign_other.set(STATE.foreign_other.get() + 1);
        }
        row(ROW_FOREIGN, tick as u32, 0, 0, r#type, 0, thread, object);
        return None;
    }
    let mut c = Candidate {
        runtime,
        parent_runtime: 0,
        created: 0,
        r#macro: 0,
        slot: connection_of(object),
        object: object.value(),
        r#type,
        assigned: 0,
    };
    if c.slot != 0 {
        STATE.connected.set(STATE.connected.get() + 1);
    }
    let mut name = [0u8; MACRO_NAME];
    if macro_of(object, &mut name, &mut c.r#macro) < 0 {
        STATE.macro_unknown.set(STATE.macro_unknown.get() + 1);
    }
    match read_address(object.offset(x4::data::component::PARENT.offset)) {
        None => c.parent_runtime = u64::MAX,
        Some(parent) if !parent.is_null() => {
            c.parent_runtime = read_u64(parent.offset(8)).filter(|id| *id != 0).unwrap_or(u64::MAX);
        }
        Some(_) => {}
    }
    Some(c)
}

/// Resolve a batch of notes: candidates in note order, then IDs parents first, then the orphans of parent cycles;
/// false on a failure (C's created_resolve).
pub fn resolve(tick: u64, count: usize, note: impl Fn(usize) -> (u64, u32), finder: &Finder) -> bool {
    let stamp = STATE.stamp.get().wrapping_add(1);
    STATE.stamp.set(stamp);
    if stamp == 0 {
        let empty = MapSlot { key: 0, value: 0, stamp: 0 };
        STATE.parents.get().expect("created_parents").with_mut(|map| map.fill(empty));
        STATE.ordinals.get().expect("created_ordinals").with_mut(|map| map.fill(empty));
        STATE.stamp.set(1);
    }
    let candidates = STATE.candidates.get().expect("created_candidates");
    let parents = STATE.parents.get().expect("created_parents");
    let mut n = 0usize;
    STATE.last_assigned.set(0);
    for i in 0..count {
        let (runtime, thread) = note(i);
        let Some(c) = candidate_of(tick, runtime, thread, finder) else {
            continue;
        };
        candidates.set_at(n, c);
        let at = map_slot(parents, runtime);
        if parents.at(at).stamp == STATE.stamp.get() {
            STATE.duplicate.set(STATE.duplicate.get() + 1);
            continue;
        }
        parents.set_at(at, MapSlot { key: runtime, value: n as u32, stamp: STATE.stamp.get() });
        n += 1;
    }
    // Parents first, then creation order: every ordinal depends on the MoveWorker's order and the parent links only.
    let mut progress = true;
    while progress {
        progress = false;
        for i in 0..n {
            let c = candidates.at(i);
            if c.assigned != 0 {
                continue;
            }
            let Some(parent) = parent_of(&c) else {
                continue;
            };
            if !give(tick, i, parent) {
                return false;
            }
            progress = true;
        }
    }
    for i in 0..n {
        if candidates.at(i).assigned == 0 {
            // A parent cycle: not a tree.
            STATE.orphans.set(STATE.orphans.get() + 1);
            if !give(tick, i, ORPHAN) {
                return false;
            }
        }
    }
    true
}

/// The gate boundary (main thread, MoveWorker joined; `tick` = the frame just run): take the pending notes, sweep,
/// resolve; false stops the gate (C's created_frame_with).
pub fn frame_with(tick: u64, finder: Option<&Finder>) -> bool {
    if STATE.recording.load(Ordering::SeqCst) == 0 {
        return true;
    }
    if c_api::failures_now() != 0 {
        return false;
    }
    if tick > TICK_LIMIT {
        return fail(x4::CText::of(c"tick_range"));
    }
    let Some(finder) = finder else {
        return fail(x4::CText::of(c"map"));
    };
    let (batch, count) = STATE.pending_lock.with_exclusive(|| {
        let batch = STATE.pending.get();
        let count = STATE.pending_count.get();
        STATE.pending.set(STATE.batch.get());
        STATE.batch.set(batch);
        STATE.pending_count.set(0);
        (batch, count)
    });
    if STATE.pending_overflow.load(Ordering::SeqCst) != 0 {
        return fail(x4::CText::of(c"pending_overflow"));
    }
    let rows = batch.as_ref().map(|batch| batch.rows());
    assert!(rows.is_some() || count == 0, "created_batch");
    let note = |i: usize| rows.map_or((0, 0), |rows| (rows[i].runtime.get(), rows[i].thread.get()));
    let ok = STATE.lock.with_exclusive(|| {
        let changes = STATE.assigned.get() + STATE.retired.get();
        sweep(tick, finder);
        let ok = resolve(tick, count as usize, note, finder);
        // Consumers that cache lookups (world_identity_generation) revalidate.
        if STATE.assigned.get() + STATE.retired.get() != changes {
            c_api::generation_bump();
        }
        ok
    });
    STATE.frames.set(STATE.frames.get() + 1);
    STATE.last_tick.set(tick);
    if ok {
        STATE.stage.set(x4::CText::of(c"frame"));
    }
    ok
}
