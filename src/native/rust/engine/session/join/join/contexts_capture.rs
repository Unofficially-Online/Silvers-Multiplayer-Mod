//! The saver's AI capture at T (main thread, MoveWorker joined): every context on X4's global list, the timed wakes
//! of AIDirector's tree in due order, the two wake vectors in slot order. A refusal leaves its site number (C's
//! join_cap_site, in source order) and the raw fields of its record in the refusal note.
use x4::Address;
use x4::CText;
use x4::data::{ai_director, ai_script_context, ai_wake_tree, std_vector};

use super::c_api::{Engine, MAX_RECORDS, TablesOut, note, note_more, reader};
use super::contexts_list::{ctx_key, ctx_list, note_ctx};
use super::state::STATE;
use super::types::{CtxRecord, VecRecord, WakeRecord};

/// Our bound on the parents from a wake node up to the header (more: refused).
const TREE_DEPTH: u32 = 128;

/// The wake flag: the context's own due differs from its node's key.
const WAKE_DUE_MOVED: u32 = 2;

/// The wake flag: the context's node is not the node that holds it.
const WAKE_NODE_MOVED: u32 = 4;

/// C's JOIN_CAP_FAIL(site): the refusing site noted, false.
pub fn fail(site: u32) -> bool {
    STATE.cap_site.set(site);
    false
}

/// A pointer-sized field at `at` + `offset` (None: unreadable).
fn field(at: usize, offset: usize) -> Option<usize> {
    reader().read::<usize>(Address::new(at).offset(offset))
}

/// C's join_ctx_cmp: by class, owner, script, version.
pub fn ctx_order(x: &CtxRecord, y: &CtxRecord) -> i32 {
    if x.klass != y.klass {
        return if x.klass < y.klass { -1 } else { 1 };
    }
    if x.owner != y.owner {
        return if x.owner < y.owner { -1 } else { 1 };
    }
    if x.script != y.script {
        return if x.script < y.script { -1 } else { 1 };
    }
    if x.version < y.version { -1 } else { i32::from(x.version > y.version) }
}

/// C's join_capture_ctx: every context's key into t's CTX records, sorted; the GATE record's count and the keys
/// that occur more than once. False with the site set (the list refused, a context not live, no memory).
pub fn capture_ctx(e: Engine, t: TablesOut) -> bool {
    let Some((list, n)) = ctx_list(e) else {
        return fail(1);
    };
    let mut cap: u32 = 0;
    for i in 0..n {
        let ctx = list.expect("join context list").at(i as usize);
        let mut k = CtxRecord::default();
        let mut flags: u32 = 0;
        if !ctx_key(e, ctx, &mut k, &mut flags) {
            note_ctx(CText::of(c"ctx"), i, ctx);
            list_free(list);
            return fail(2);
        }
        if !t.ctx_push(&mut cap, &k) {
            note(|row| {
                row.append_text("ctx#").append_uint(i).append_text(",check=memory");
            });
            list_free(list);
            return fail(3);
        }
    }
    list_free(list);
    let ambiguous = t.ctx_with(|records| {
        x4::crt::sort(records, ctx_order);
        (1..records.len()).filter(|&i| ctx_order(&records[i - 1], &records[i]) == 0).count() as u32
    });
    t.gate_ctx_set(t.ctx_count(), ambiguous);
    true
}

/// C's free(list) of the context list's block (None: C's NULL).
fn list_free(list: Option<x4::crt::CBlock<usize>>) {
    if let Some(block) = list {
        block.free();
    }
}

/// C's join_tree_next: the in-order successor of `node` in the wake tree (AIDirector::Move's walk), the header
/// when none; 0 with the site set and the note when a link is unreadable or the tree deeper than TREE_DEPTH.
pub fn tree_next(node: usize, header: usize) -> usize {
    let Some(mut right) = field(node, ai_wake_tree::proposed::NODE_RIGHT) else {
        note(|row| {
            row.append_text("check=tree_right,node=").append_hex_u64(node as u64);
        });
        fail(4);
        return 0;
    };
    if right != 0 {
        loop {
            let Some(left) = field(right, ai_wake_tree::proposed::NODE_LEFT.offset) else {
                note(|row| {
                    row.append_text("check=tree_left,node=").append_hex_u64(node as u64);
                    row.append_text(",at=").append_hex_u64(right as u64);
                });
                fail(5);
                return 0;
            };
            if left == 0 {
                return right;
            }
            right = left;
        }
    }
    tree_up(node, header)
}

/// The successor above `node`: the first parent reached from its left side (the header: none).
fn tree_up(node: usize, header: usize) -> usize {
    let mut cur = node;
    let mut parent: usize = 0;
    for _ in 0..TREE_DEPTH {
        let read = field(cur, ai_wake_tree::proposed::NODE_PARENT);
        if let Some(found) = read {
            parent = found;
        }
        if read.is_none() || parent == 0 {
            note(|row| {
                row.append_text("check=tree_parent,node=").append_hex_u64(node as u64);
                row.append_text(",at=").append_hex_u64(cur as u64);
                row.append_text(",parent=").append_hex_u64(parent as u64);
            });
            fail(6);
            return 0;
        }
        if parent == header {
            return header;
        }
        let Some(left) = field(parent, ai_wake_tree::proposed::NODE_LEFT.offset) else {
            note(|row| {
                row.append_text("check=tree_up,node=").append_hex_u64(node as u64);
                row.append_text(",parent=").append_hex_u64(parent as u64);
            });
            fail(7);
            return 0;
        };
        if left == cur {
            return parent;
        }
        cur = parent;
    }
    note(|row| {
        row.append_text("check=tree_depth,node=").append_hex_u64(node as u64);
    });
    fail(8);
    0
}

/// C's join_capture_wake: every timed wake of AIDirector's tree in due order into t's WAKE records, the count
/// checked against the header's; false with the site set.
pub fn capture_wake(e: Engine, t: TablesOut) -> bool {
    let header = e.director().offset(ai_director::proposed::WAKE_TREE).value();
    let read = reader();
    let first = field(header, ai_wake_tree::proposed::LEFTMOST.offset);
    let size = if first.is_some() {
        read.read::<u64>(Address::new(header).offset(ai_wake_tree::proposed::SIZE))
    } else {
        None
    };
    let mut node = first.unwrap_or(0);
    let Some(size) = size.filter(|&s| s <= u64::from(MAX_RECORDS)) else {
        let size = size.unwrap_or(0);
        note(|row| {
            row.append_text("check=tree_header,header=").append_hex_u64(header as u64);
            row.append_text(",first=").append_hex_u64(node as u64);
            row.append_text(",size=").append_u64(size);
        });
        return fail(9);
    };
    let mut cap: u32 = 0;
    let mut seen: u64 = 0;
    while node != 0 && node != header {
        seen += 1;
        if !wake_take(e, t, node, size, seen, &mut cap) {
            return false;
        }
        node = tree_next(node, header);
    }
    if node == 0 {
        return false;
    }
    if seen != size {
        note(|row| {
            row.append_text("check=tree_count,seen=").append_u64(seen);
            row.append_text(",size=").append_u64(size);
        });
        return fail(14);
    }
    t.gate_wake_count_set(t.wake_count());
    true
}

/// One wake node into t's WAKE records (C's loop body); false with the site set.
fn wake_take(e: Engine, t: TablesOut, node: usize, size: u64, seen: u64, cap: &mut u32) -> bool {
    let read = reader();
    let key = if seen > size {
        None
    } else {
        read.read::<u64>(Address::new(node).offset(ai_wake_tree::proposed::NODE_KEY))
    };
    let ctx = if key.is_some() { field(node, ai_wake_tree::proposed::NODE_CONTEXT.offset) } else { None };
    let (Some(key), Some(ctx)) = (key, ctx) else {
        let index = t.wake_count();
        note(|row| {
            row.append_text("wake#")
                .append_uint(index)
                .append_text(",check=node,node=")
                .append_hex_u64(node as u64);
            row.append_text(",size=").append_u64(size);
        });
        return fail(10);
    };
    let mut k = CtxRecord::default();
    let mut flags: u32 = 0;
    if ctx == 0 || !ctx_key(e, ctx, &mut k, &mut flags) {
        note_ctx(CText::of(c"wake"), t.wake_count(), ctx);
        note_more(|row| {
            row.append_text(",node=").append_hex_u64(node as u64);
        });
        return fail(11);
    }
    let at = Address::new(ctx);
    let reason = read.read::<u32>(at.offset(ai_script_context::WAKE_REASON));
    let due = if reason.is_some() { read.read::<u64>(at.offset(ai_script_context::WAKE_TIME)) } else { None };
    let back = if due.is_some() { field(ctx, ai_script_context::WAKE_NODE) } else { None };
    let (Some(reason), Some(due), Some(back)) = (reason, due, back) else {
        let index = t.wake_count();
        note(|row| {
            row.append_text("wake#")
                .append_uint(index)
                .append_text(",check=ctx_fields,ctx=")
                .append_hex_u64(ctx as u64);
        });
        return fail(12);
    };
    let moved = if due != key { WAKE_DUE_MOVED } else { 0 };
    let elsewhere = if back != node { WAKE_NODE_MOVED } else { 0 };
    let w = WakeRecord {
        owner: k.owner,
        script: k.script,
        due: key,
        klass: k.klass,
        version: k.version,
        reason,
        flags: flags | moved | elsewhere,
    };
    if !t.wake_push(cap, &w) {
        let index = t.wake_count();
        note(|row| {
            row.append_text("wake#").append_uint(index).append_text(",check=memory");
        });
        return fail(13);
    }
    true
}

/// C's join_capture_vec: the director's wake-vector index and both wake vectors' contexts in slot order (holes
/// left by ClearWake skipped) into t's VEC records with their wake mask and position. False with the site set.
pub fn capture_vec(e: Engine, t: TablesOut) -> bool {
    let director = e.director();
    let Some(index) = reader().read::<u32>(director.offset(ai_director::WAKE_VECTOR_INDEX)) else {
        note(|row| {
            row.append_text("check=vec_index,director=").append_hex_u64(director.value() as u64);
        });
        return fail(15);
    };
    t.gate_vec_index_set(index);
    let mut cap: u32 = 0;
    for v in 0..2u32 {
        let vector = director.offset(ai_director::WAKE_VECTORS + (v * std_vector::proposed::SIZE) as usize);
        let Some(position) = vector_take(e, t, vector, v, &mut cap) else {
            return false;
        };
        t.gate_vec_set(v, position);
    }
    true
}

/// One wake vector's contexts into t's VEC records: how many (None with the site set).
fn vector_take(e: Engine, t: TablesOut, vector: Address, v: u32, cap: &mut u32) -> Option<u32> {
    let read = reader();
    let begin = read.read::<usize>(vector.offset(std_vector::proposed::BEGIN));
    let end =
        if begin.is_some() { read.read::<usize>(vector.offset(std_vector::proposed::END)) } else { None };
    let (begin, end) = match (begin, end) {
        (Some(b), Some(e)) if e >= b && (e - b) % 8 == 0 => (b, e),
        _ => {
            let (b, e) = (begin.unwrap_or(0), end.unwrap_or(0));
            note(|row| {
                row.append_text("vec")
                    .append_uint(v)
                    .append_text(",check=vector,begin=")
                    .append_hex_u64(b as u64);
                row.append_text(",end=").append_hex_u64(e as u64);
            });
            fail(16);
            return None;
        }
    };
    let mut position: u32 = 0;
    for p in (begin..end).step_by(8) {
        let at = ((p - begin) / 8) as u32;
        let Some(ctx) = field(p, 0) else {
            note(|row| {
                row.append_text("vec").append_uint(v).append_text("#").append_uint(at);
                row.append_text(",check=entry,at=").append_hex_u64(p as u64);
            });
            fail(17);
            return None;
        };
        if ctx == 0 {
            continue;
        }
        let mut k = CtxRecord::default();
        let mut flags: u32 = 0;
        if !ctx_key(e, ctx, &mut k, &mut flags) {
            note_ctx(CText::of(c"vec"), at, ctx);
            note_more(|row| {
                row.append_text(",vector=").append_uint(v);
            });
            fail(18);
            return None;
        }
        let Some(mask) = read.read::<u32>(Address::new(ctx).offset(ai_script_context::WAKE_MASK)) else {
            note(|row| {
                row.append_text("vec").append_uint(v).append_text("#").append_uint(at);
                row.append_text(",check=mask,ctx=").append_hex_u64(ctx as u64);
            });
            fail(18);
            return None;
        };
        let r = VecRecord {
            owner: k.owner,
            script: k.script,
            klass: k.klass,
            version: k.version,
            vector: v,
            position,
            mask,
            pad: 0,
        };
        position += 1;
        if !t.vec_push(cap, &r) {
            note(|row| {
                row.append_text("vec")
                    .append_uint(v)
                    .append_text("#")
                    .append_uint(at)
                    .append_text(",check=memory");
            });
            fail(19);
            return None;
        }
    }
    Some(position)
}
