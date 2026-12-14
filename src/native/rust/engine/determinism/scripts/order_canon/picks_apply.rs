//! The candidate pick (C's oc_pick): the 14 calls of GenerateLoadout's pick come here through one stub; the
//! candidates are put in macro ID order ('canonical') or checked ('observe'), then X4's pick runs.
use core::sync::atomic::Ordering;

use x4::data::{equipment_candidate, std_vector, vector};
use x4::{Address, CText};

use super::c_api::{macro_name, native_pick, sort_candidates};
use super::rows_write::{ring_in_window, write_note};
use super::state::STATE;
use super::types::{Args, CANDIDATE_BYTES, Mode, NAME_BYTES, NODES};

/// A failure: the stage names it, the gate's check stops the session at its turn.
fn fail(why: CText) {
    STATE.stage.set(why);
    STATE.failures.fetch_add(1, Ordering::SeqCst);
}

/// The macro of candidate `i` of the list starting at `begin`.
fn candidate_macro(begin: Address, i: usize) -> u64 {
    begin.offset(i * CANDIDATE_BYTES + equipment_candidate::proposed::MACRO).load_plain::<u64>()
}

/// C's strcmp of two zero-ended names: the sign of the first differing byte (as unsigned).
fn compare_names(a: &[u8; NAME_BYTES], b: &[u8; NAME_BYTES]) -> i32 {
    for (&x, &y) in a.iter().zip(b.iter()) {
        if x != y {
            return i32::from(x) - i32::from(y);
        }
        if x == 0 {
            return 0;
        }
    }
    0
}

/// Whether the shown candidates moved: after the sort ('canonical') any of them changed place; else ('observe') two
/// neighbours are out of ID order.
fn resolve_moved(vector_object: Address, begin: Address, before: &[u64]) -> bool {
    let mut moved = false;
    if STATE.mode.get() == Mode::CANONICAL {
        if let Some(why) = sort_candidates(vector_object) {
            fail(why);
        }
        for (i, &macro_before) in before.iter().enumerate() {
            if moved {
                break;
            }
            moved = candidate_macro(begin, i) != macro_before;
        }
    } else {
        let mut names = [[0u8; NAME_BYTES]; 2];
        let mut i = 0;
        while i + 1 < before.len() && !moved {
            macro_name(Address::new(before[i] as usize), &mut names[0]);
            macro_name(Address::new(before[i + 1] as usize), &mut names[1]);
            moved = compare_names(&names[0], &names[1]) > 0;
            i += 1;
        }
    }
    moved
}

/// Pick `site` (its call's RVA, 0 when unknown) with X4's arguments: a list of two or more candidates (`args[0]`,
/// a std::vector of candidate entries) is ordered or checked, counted and rowed; then X4's pick (or the test's).
pub fn apply_pick(site: u32, args: &Args) -> u64 {
    STATE.picks_seen.bump();
    let vector_object = args[0];
    let begin = vector_object.offset(std_vector::proposed::BEGIN).load_plain::<Address>();
    let end = vector_object.offset(vector::END).load_plain::<Address>();
    let count = end.value().wrapping_sub(begin.value()) / CANDIDATE_BYTES;
    if count >= 2 {
        let shown = count.min(NODES);
        let mut before = [0u64; NODES];
        for (i, macro_before) in before.iter_mut().enumerate().take(shown) {
            *macro_before = candidate_macro(begin, i);
        }
        let moved = resolve_moved(vector_object, begin, &before[..shown]);
        if moved {
            STATE.moved.bump();
        }
        if let Some(ring) = ring_in_window() {
            write_note(&ring, site, &before[..shown], moved);
        }
    }
    native_pick(args)
}
