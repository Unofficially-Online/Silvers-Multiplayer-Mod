//! The PATH and REGION savers (session/join/join_world/pathing.h): the pathing manager's batch vectors, batches,
//! their members and its new-agent list as PATH records (members by their owner's portable key), and every hazard
//! region's damage field times as REGION records. Every X4 read goes through the join's reader; a ring list is
//! walked with every link checked both ways, its nodes kept in a block of the C heap as C's (C callers free it).
use x4::Address;
use x4::c::*;
use x4::crt::CBlock;
use x4::image;

use super::c_api::{self, Tables};
use super::health_read::read_in_place;
use super::records::*;
use super::shapes_flight::{self, PATH_BATCHES_MAX, PATH_LIST_MAX};

/// g_PathingManager (C's JOIN_PATH_MANAGER, path_determinism's PATH_DET_MANAGER).
pub const PATH_MANAGER: u32 = x4::data::pathing_manager::global::INSTANCE.rva;
/// The new-agent list: its count, then its sentinel (C's JOIN_PATH_PENDING).
pub const PATH_PENDING: usize = 0x170;
/// The two batch vectors {begin, end, capacity} (C's JOIN_PATH_VECTORS).
pub const PATH_VECTORS: usize = 0x180;
/// AssignAgentToBatch's round-robin index of vector 0; vector 1's follows (C's JOIN_PATH_NEXT).
pub const PATH_NEXT: usize = 0x1b8;
/// A batch: +0 flag byte, +8 count, +0x10 sentinel, +0x18 cursor (C's JOIN_PATH_BATCH).
pub const PATH_BATCH: usize = 0x20;
/// An Agent's owner, the ship whose Agent it is (path_determinism's PATH_DET_AGENT_OWNER).
pub const AGENT_OWNER: usize = x4::data::navigation_agent::COMPONENT;
/// A region's field vector {begin, end} (region_rng's REGION_RNG_FIELDS).
pub const REGION_FIELDS: usize = x4::data::region::FIELDS;
/// The most fields a region may hold (region_rng's REGION_RNG_FIELD_MAX).
pub const REGION_FIELD_MAX: usize = 256;
/// U::Regions::DamageField's vtable (region_rng's REGION_RNG_FIELD_VTABLE).
pub const DAMAGE_FIELD_VTABLE: u32 = x4::data::damage_field::global::VTABLE.rva;
/// A damage field's last pass time (region_rng's REGION_RNG_LAST).
pub const DAMAGE_LAST: usize = x4::data::damage_field::LAST_PASS_TIME;
/// A damage field's next pass time (region_rng's REGION_RNG_DUE).
pub const DAMAGE_DUE: usize = x4::data::damage_field::NEXT_PASS_TIME;

/// The nodes of a ring list in a block of the C heap (none for an empty list); freed when dropped unless handed
/// to C.
pub struct Ring {
    /// The block (C's malloc'd `uintptr_t *`, NULL for no node).
    block: Option<CBlock<usize>>,
    /// The nodes in it.
    count: usize,
}

impl Ring {
    /// The nodes, in list order.
    fn nodes<R>(&self, body: impl FnOnce(&[usize]) -> R) -> R {
        match self.block {
            Some(block) => block.with(|all| body(&all[..self.count])),
            None => body(&[]),
        }
    }

    /// The block for a C caller, who frees it (C's `*out`).
    pub fn into_c(self) -> *mut usize {
        let at = self.block.map_or(core::ptr::null_mut(), CBlock::as_ptr);
        core::mem::forget(self);
        at
    }
}

impl Drop for Ring {
    /// C's free(nodes).
    fn drop(&mut self) {
        if let Some(block) = self.block.take() {
            block.free();
        }
    }
}

/// The nodes of a ring list from its sentinel, every link checked both ways, and their count (C's join_path_ring;
/// `what` names the list in the note). None with the refusal note.
pub fn ring(sentinel: usize, count: u64, what: *const c_char) -> Option<Ring> {
    let reader = c_api::reader();
    if sentinel == 0 || count > u64::from(PATH_LIST_MAX) {
        c_api::note_ring(what, sentinel, count);
        return None;
    }
    let count = count as usize;
    let mut ring = Ring { block: None, count: 0 };
    if count != 0 {
        let Some(block) = CBlock::<usize>::allocate(count) else {
            c_api::note_text(c"memory");
            return None;
        };
        ring.block = Some(block);
    }
    let Some(mut node) = reader.read::<usize>(Address::new(sentinel).offset(8)) else {
        c_api::note_ring_head(what);
        return None;
    };
    let mut prev = sentinel;
    for i in 0..count {
        let linked = node != 0 && node != sentinel && reader.read::<usize>(Address::new(node)) == Some(prev);
        let next = if linked { reader.read::<usize>(Address::new(node).offset(8)) } else { None };
        let Some(next) = next else {
            c_api::note_ring_link(what, i as u64, node);
            return None;
        };
        ring.block.expect("a block for every node").set_at(i, node);
        ring.count = i + 1;
        prev = node;
        node = next;
    }
    if node != sentinel || reader.read::<usize>(Address::new(sentinel)) != Some(prev) {
        c_api::note_ring_close(what, count as u64, node);
        return None;
    }
    Some(ring)
}

/// A list node's Agent's owner by its portable key, 0 for none (C's join_path_owner).
pub fn owner(node: usize) -> u64 {
    let reader = c_api::reader();
    let read =
        |at: usize, by: usize| reader.read::<usize>(Address::new(at).offset(by)).filter(|&value| value != 0);
    let runtime =
        read(node, 0x10).and_then(|agent| read(agent, AGENT_OWNER)).and_then(|owner| read(owner, 8));
    match runtime {
        Some(runtime) => c_api::keyed(runtime as u64).unwrap_or(0),
        None => 0,
    }
}

/// The pathing manager, NULL when unreadable (C's join_path_manager).
pub fn manager() -> Address {
    let global = Address::new(image::p(PATH_MANAGER) as usize);
    c_api::reader().read::<Address>(global).unwrap_or(Address::NULL)
}

/// Batch vector `v`'s begin and batch count: None unless a whole number of batches within the bound (C's
/// join_path_vector).
pub fn vector(manager: Address, v: u32) -> Option<(usize, u32)> {
    let [begin, end] =
        c_api::reader().read::<[usize; 2]>(manager.offset(PATH_VECTORS + 0x18 * v as usize))?;
    let bytes = end.checked_sub(begin)?;
    if bytes % PATH_BATCH != 0 || bytes / PATH_BATCH > PATH_BATCHES_MAX as usize {
        return None;
    }
    Some((begin, (bytes / PATH_BATCH) as u32))
}

/// One batch of a batch vector as the manager holds it.
#[repr(C)]
#[derive(Default)]
pub struct Batch {
    /// The flag byte.
    pub flag: u8,
    /// The member count.
    pub count: u64,
    /// The member list's sentinel.
    pub sentinel: usize,
    /// The next member to run (the sentinel when empty).
    pub cursor: usize,
}

/// A batch's fields at `at` (the admission also reports incomplete reads).
fn batch_read(at: usize) -> Option<Batch> {
    let reader = c_api::reader();
    let at = Address::new(at);
    Some(Batch {
        flag: reader.read::<u8>(at)?,
        count: reader.read::<u64>(at.offset(8))?,
        sentinel: reader.read::<usize>(at.offset(0x10))?,
        cursor: reader.read::<usize>(at.offset(0x18))?,
    })
}

/// A batch's fields read into `batch` in order, each in place, stopping at the first that fails (the admission
/// reports the fields as far as they were read); true when all four were read.
pub fn batch_read_into(at: usize, batch: &mut Batch) -> bool {
    let reader = c_api::reader();
    let at = Address::new(at);
    read_in_place(reader, at, &mut batch.flag)
        && read_in_place(reader, at.offset(8), &mut batch.count)
        && read_in_place(reader, at.offset(0x10), &mut batch.sentinel)
        && read_in_place(reader, at.offset(0x18), &mut batch.cursor)
}

/// AVDC walks the same batches without requiring a complete ring or a valid cursor.
pub fn batch_members(at: usize) -> Option<(usize, u64)> {
    batch_read(at).map(|batch| (batch.sentinel, batch.count))
}

/// One PATH record appended; false with the note "memory".
fn push_path(t: Tables, cap: &mut u32, r: PathRecord) -> bool {
    t.push_path(cap, &r) || c_api::note_text(c"memory")
}

/// A PATH record of `kind` with every field named.
fn path_record(kind: u32, vector: u32, batch: u32, position: u32, value: u32) -> PathRecord {
    PathRecord { portable: 0, kind, vector, batch, position, value, flags: 0 }
}

/// A member or new agent by its owner's portable key, flagged local without one.
fn owned(mut r: PathRecord, node: usize) -> PathRecord {
    r.portable = owner(node);
    r.flags = if r.portable != 0 { 0 } else { PATH_LOCAL };
    r
}

/// A batch's records: the BATCH record (members false) or its MEMBER records. False with the refusal note.
fn capture_batch(t: Tables, cap: &mut u32, members: bool, v: u32, b: u32, begin: usize) -> bool {
    let Some(batch) = batch_read(begin.wrapping_add(b as usize * PATH_BATCH)) else {
        return c_api::note_path_batch(v, b);
    };
    let Some(ring) = ring(batch.sentinel, batch.count, c"batch".as_ptr()) else {
        c_api::note_more_vector_batch(v, b);
        return false;
    };
    let cursor = ring.nodes(|nodes| nodes.iter().position(|&node| node == batch.cursor));
    let cursor = match cursor {
        Some(at) => at as u32,
        None if batch.count == 0 && batch.cursor == batch.sentinel => 0,
        None => return c_api::note_path_cursor(v, b, batch.cursor),
    };
    if !members {
        let mut r = path_record(PATH_KIND_BATCH, v, b, cursor, batch.count as u32);
        r.flags = u32::from(batch.flag);
        return push_path(t, cap, r);
    }
    ring.nodes(|nodes| {
        nodes.iter().enumerate().all(|(i, &node)| {
            push_path(t, cap, owned(path_record(PATH_KIND_MEMBER, v, b, i as u32, 0), node))
        })
    })
}

/// A vector's round-robin index lies on one of its batches, or is 0 without batches.
fn next_fits(next: u64, batches: u32) -> bool {
    if batches != 0 { next < u64::from(batches) } else { next == 0 }
}

/// The saver: PATH (C's join_capture_path). False with the refusal note.
pub fn capture_path(t: Tables) -> bool {
    let reader = c_api::reader();
    let manager = manager();
    let mut cap = 0u32;
    if manager.is_null() {
        return c_api::note_text(c"path,check=manager");
    }
    let Some(next) = reader.read::<[u64; 2]>(manager.offset(PATH_NEXT)) else {
        return c_api::note_text(c"path,check=next");
    };
    let mut vectors = [(0usize, 0u32); 2];
    for v in 0..2u32 {
        let found = vector(manager, v).filter(|&(_, nb)| next_fits(next[v as usize], nb));
        let Some((begin, nb)) = found else {
            return c_api::note_path_vector(v, next[v as usize]);
        };
        vectors[v as usize] = (begin, nb);
        if !push_path(t, &mut cap, path_record(PATH_KIND_MANAGER, v, nb, 0, next[v as usize] as u32)) {
            return false;
        }
    }
    for members in [false, true] {
        for (v, &(begin, nb)) in (0u32..).zip(&vectors) {
            for b in 0..nb {
                if !capture_batch(t, &mut cap, members, v, b, begin) {
                    return false;
                }
            }
        }
    }
    let count = reader.read::<u64>(manager.offset(PATH_PENDING));
    let sentinel = count.and_then(|_| reader.read::<usize>(manager.offset(PATH_PENDING + 8)));
    let (Some(count), Some(sentinel)) = (count, sentinel) else {
        return c_api::note_text(c"path,check=pending");
    };
    let Some(ring) = ring(sentinel, count, c"pending".as_ptr()) else {
        return false;
    };
    let pushed = ring.nodes(|nodes| {
        nodes.iter().enumerate().all(|(i, &node)| {
            push_path(t, &mut cap, owned(path_record(PATH_KIND_PENDING, 0, 0, i as u32, 0), node))
        })
    });
    drop(ring);
    if !pushed {
        return false;
    }
    shapes_flight::path(t.path()) || c_api::note_text(c"path,check=shape")
}

/// REGION records' order: by region, then field (C's join_region_cmp).
pub fn region_order(a: &RegionRecord, b: &RegionRecord) -> i32 {
    (a.region, a.field).cmp(&(b.region, b.field)) as i32
}

/// A region's field vector's begin and count: None unless readable and bounded (C's join_region_fields).
pub fn region_fields(region: Address) -> Option<(usize, u32)> {
    let [begin, end] = c_api::reader().read::<[usize; 2]>(region.offset(REGION_FIELDS))?;
    let bytes = end.checked_sub(begin)?;
    if bytes % 8 != 0 || bytes / 8 > REGION_FIELD_MAX || (end > begin && begin == 0) {
        return None;
    }
    Some((begin, (bytes / 8) as u32))
}

/// The field at index `i` when it is a DamageField; NULL otherwise (C's join_region_damage).
pub fn region_damage(begin: usize, i: u32) -> Address {
    let reader = c_api::reader();
    let field = reader.read::<Address>(Address::new(begin.wrapping_add(8 * i as usize)));
    let damage = image::p(DAMAGE_FIELD_VTABLE) as usize;
    field
        .filter(|field| !field.is_null() && reader.read::<usize>(*field) == Some(damage))
        .unwrap_or(Address::NULL)
}

/// The saver: a region's damage fields into REGION (C's join_capture_region). False with the refusal note.
pub fn capture_region(t: Tables, region: Address, portable: u64, cap: &mut u32) -> bool {
    let reader = c_api::reader();
    let Some((begin, n)) = region_fields(region) else {
        return c_api::note_region_fields(portable);
    };
    for i in 0..n {
        let field = region_damage(begin, i);
        if field.is_null() {
            continue;
        }
        let last = reader.read::<u64>(field.offset(DAMAGE_LAST));
        let due = last.and_then(|_| reader.read::<u64>(field.offset(DAMAGE_DUE)));
        let (Some(last), Some(due)) = (last, due) else {
            return c_api::note_region_times(portable, i);
        };
        let g = RegionRecord { region: portable, last, due, field: i, flags: 0 };
        if !t.push_region(cap, &g) {
            return c_api::note_text(c"memory");
        }
    }
    true
}
