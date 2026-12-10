//! At the first pathing wake after the arm (path_release, the pathing thread waiting): both batch vectors resized
//! to the split for W with X4's own code and both round-robin indices set to 0 (C: wlay_apply, wlay_resize).
use x4::data::pathing_manager::{BATCHES, NEW_AGENTS};
use x4::{Address, CText, Ordering, gate};

use super::batches_verify::batch_empty;
use super::c_api;
use super::state::STATE;
use super::types::{BATCH_BYTES, NEXT, NEXT_STRIDE, VECTOR_CAPACITY, VECTOR_END, VECTOR_STRIDE, VECTORS};

/// Refused at `why`: the stage named; false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Vector `v`'s {begin, end, capacity} words in the pathing manager.
fn vector_of(manager: Address, v: usize) -> Address {
    manager.offset(BATCHES + VECTOR_STRIDE * v)
}

/// Batch `b` of a vector that begins at `begin`.
fn batch_at(begin: usize, b: u32) -> Address {
    Address::new(begin.wrapping_add(b as usize * BATCH_BYTES))
}

/// Lay the batches out (manager: X4's, read by the caller). True when laid out or nothing pending; false refused,
/// the stage says why (the gate's step check then stops).
pub fn apply(manager: Option<Address>) -> bool {
    if STATE.pending.load(Ordering::SeqCst) == 0 {
        return true;
    }
    STATE.pending.swap(0, Ordering::SeqCst);
    let Some(manager) = manager else {
        return refuse(c"manager");
    };
    let Some(pending) = manager.offset(NEW_AGENTS).read::<u64>() else {
        return refuse(c"unreadable");
    };
    for v in 0..VECTORS {
        let Some([begin, end, capacity]) = vector_of(manager, v).read::<[usize; 3]>() else {
            return refuse(c"unreadable");
        };
        if begin == 0 || end < begin || capacity < end || (end - begin) % BATCH_BYTES != 0 {
            return refuse(c"unreadable");
        }
        let native = ((end - begin) / BATCH_BYTES) as u32;
        STATE.native.set_at(v, native);
        for b in 0..native {
            let batch = batch_at(begin, b);
            if !batch_empty(batch) || batch.load_plain::<u8>() != v as u8 {
                return refuse(c"occupied");
            }
        }
    }
    // Agents waiting on the new-agent list are dealt at the pass: after the layout, from index 0.
    STATE.pending_agents.set(pending);
    if STATE.pc.get() != 0 {
        resize(manager, STATE.pc_layout.get()); // test: this client's PC as X4 would lay it out
    }
    resize(manager, STATE.layout.get());
    for v in 0..VECTORS {
        let index = manager.offset(NEXT + NEXT_STRIDE * v);
        STATE.next.set_at(v, index.read::<u32>().unwrap_or(u32::MAX));
        index.store_plain::<u64>(0);
    }
    if !layout_ok(manager) {
        return refuse(c"layout");
    }
    STATE.applied.set(true);
    STATE.pass_at_tick.set(gate::tick());
    STATE.stage.set(CText::of(c"laid_out"));
    true
}

/// The result checked: each vector holds the layout's count of batches, each of its kind and empty.
fn layout_ok(manager: Address) -> bool {
    for v in 0..VECTORS {
        let vector = vector_of(manager, v);
        let begin = vector.load_plain::<usize>();
        let end = vector.offset(VECTOR_END).load_plain::<usize>();
        let want = STATE.layout.at(v);
        if end.wrapping_sub(begin) != want as usize * BATCH_BYTES {
            return false;
        }
        for b in 0..want {
            let batch = batch_at(begin, b);
            if !batch_empty(batch) || batch.load_plain::<u8>() != v as u8 {
                return false;
            }
        }
    }
    true
}

/// Both vectors resized to `want` batches with X4's own code (plain reads and writes of X4's vector words, as
/// X4's): surplus batches destroyed, missing ones made as the constructor makes them. Every batch is empty.
fn resize(manager: Address, want: [u32; VECTORS]) {
    for (v, &want) in want.iter().enumerate() {
        let vector = vector_of(manager, v);
        let end_word = vector.offset(VECTOR_END);
        let begin = vector.load_plain::<usize>();
        let mut have = (end_word.load_plain::<usize>().wrapping_sub(begin) / BATCH_BYTES) as u32;
        if have > want {
            let begin = vector.load_plain::<usize>();
            let end = end_word.load_plain::<usize>();
            let keep = begin.wrapping_add(want as usize * BATCH_BYTES);
            c_api::destroy(Address::new(keep), Address::new(end));
            end_word.store_plain::<usize>(keep);
        } else if have < want {
            let capacity = (vector
                .offset(VECTOR_CAPACITY)
                .load_plain::<usize>()
                .wrapping_sub(vector.load_plain::<usize>())
                / BATCH_BYTES) as u64;
            if capacity < u64::from(want) {
                // X4's reserve would copy each cursor, which then names a freed sentinel: grow from empty.
                let begin = vector.load_plain::<usize>();
                let end = end_word.load_plain::<usize>();
                c_api::destroy(Address::new(begin), Address::new(end));
                end_word.store_plain::<usize>(begin);
                have = 0;
                c_api::reserve(vector, u64::from(want));
            }
            for _ in have..want {
                let element = Address::new(end_word.load_plain::<usize>());
                element.store_plain::<u8>(v as u8);
                c_api::construct_list(element);
                end_word.store_plain::<usize>(element.value().wrapping_add(BATCH_BYTES));
            }
        }
    }
}
