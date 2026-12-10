//! What the C unit sees of join IDs while C code still reads it (tools/dev/rust_shell.py), and what it takes from
//! the runtime IDs' C names (X4's ID map: counts, link words, used bits, generations; the load list's counts).
//! The hooks, the per-thread state, placing, the replay, the cues, arm and restore stay C (join_ids/c_*.h).
use x4::c::*;
use x4::{Address, CText, Row};

use super::state::STATE;
use super::{skip_to, write_status};

/// The map's free-list head and free count (C's rid_counts(map).head and .free, read once).
pub fn counts_of(map: Address) -> (u32, u32) {
    let (mut head, mut free) = (0, 0);
    counts_raw(map, &mut head, &mut free);
    (head, free)
}

/// A slot's link word (C's rid_slot); null when the slot's block does not exist.
pub fn slot_word(map: Address, slot: u32) -> Address {
    slot_word_raw(map, slot)
}

/// Whether a slot is in use (C's rid_slot_used; a slot without a block counts as used).
pub fn slot_used(map: Address, slot: u32) -> bool {
    slot_used_raw(map, slot) != 0
}

/// A slot's generation (C's rid_slot_generation).
pub fn slot_generation(map: Address, slot: u32) -> u32 {
    slot_generation_raw(map, slot)
}

/// The load list's allocations so far (C's join_ids_list.allocs).
pub fn load_list_allocs() -> u64 {
    load_list_allocs_raw()
}

/// The load list's free slots (C's join_ids_list.free).
pub fn load_list_free() -> u32 {
    load_list_free_raw()
}

/// join_ids_skip for C: 1, or 0 with the reason in `*why` (written only then, as C).
fn skip_c(map: Address, want: u32, why: *mut *const c_char) -> c_int {
    match skip_to(map, want) {
        Ok(()) => 1,
        Err(reason) => {
            assert!(!why.is_null(), "join_ids_skip why"); // C writes through it unchecked
            put(why, CText::of(reason).as_ptr());
            0
        }
    }
}

x4::c_api! {
    module "session/join/join_ids" prefix x4jids;
    state {
        join_ids_stage: CText = STATE.stage;
        join_ids_nodes: Volatile<i64> = STATE.nodes;
        join_ids_conns: Volatile<i64> = STATE.conns;
        join_ids_noid: Volatile<i64> = STATE.noid;
        join_ids_placed: Volatile<i64> = STATE.placed;
        join_ids_refused: Volatile<i64> = STATE.refused;
        join_ids_equal: Volatile<i64> = STATE.equal;
        join_ids_other: Volatile<i64> = STATE.other;
        join_ids_appended: Volatile<i64> = STATE.appended;
        join_ids_skipped: Volatile<i64> = STATE.skipped;
    }
    functions {
        fn join_ids_skip(map: Address, want: u32, why: *mut *const c_char) -> c_int = skip_c(map, want, why);
        fn join_ids_status(out: *mut c_char, capacity: usize) -> c_int = write_status(Row::begin_c(out, capacity));
    }
    imports {
        fn counts_raw(map: Address, head: &mut u32, free: &mut u32) =
            "({ const rid_counts_t c_ = rid_counts(map); *head = c_.head; *free = c_.free; })";
        fn slot_word_raw(map: Address, slot: u32) -> Address = "(unsigned char *)rid_slot(map, slot)";
        fn slot_used_raw(map: Address, slot: u32) -> c_int = "rid_slot_used(map, slot)";
        fn slot_generation_raw(map: Address, slot: u32) -> u32 = "rid_slot_generation(map, slot)";
        fn load_list_allocs_raw() -> u64 = "join_ids_list.allocs";
        fn load_list_free_raw() -> u32 = "join_ids_list.free";
    }
    c_includes {
        "session/join/join_ids/c_kept_place.h";
        "session/join/join_ids/c_kept_arm.h";
    }
}
