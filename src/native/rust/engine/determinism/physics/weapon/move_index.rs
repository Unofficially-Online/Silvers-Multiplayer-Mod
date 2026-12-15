//! Skip empty fixture slots in Move. Each bit denotes a registered sample. Scan the set bits in exactly
//! actor/slot order, including the original runtime-ID test on a matching pointer. Registration is the
//! only live writer. Rebuild at arm to cover existing fixtures and set the bit on every later addition.
use x4::Cell;
use x4::c::Opaque;
use x4::data::component;
use x4::lua::Lua;

use super::c_api::{self, Gun};
use super::types::{ACTORS, SLOTS};
use crate::determinism::move_cost::{Cut, VERIFY};

/// Slots in the complete table.
const SIZE: usize = ACTORS * SLOTS;
/// Sixty-four slots per word, in scan order.
const WORDS: usize = SIZE.div_ceil(64);
/// Live state belongs to the registration and Move thread.
static OCCUPIED: Cell<[u64; WORDS]> = Cell::new([0; WORDS]);
/// Per-session counter of avoided sample comparisons.
static CUT: Cut = Cut::new("slots_saved", &crate::determinism::cut_rows::CM3A);

/// A registration that populated a formerly empty slot.
pub fn added(index: usize) {
    if CUT.mode() != 0 {
        let word = index / 64;
        OCCUPIED.set_at(word, OCCUPIED.at(word) | (1 << (index % 64)));
    }
}

/// Index the current samples. Used with a synthetic table by the installation check.
fn build(mut occupied: impl FnMut(usize) -> bool) -> [u64; WORDS] {
    let mut bits = [0; WORDS];
    for i in 0..SIZE {
        if occupied(i) {
            bits[i / 64] |= 1 << (i % 64);
        }
    }
    bits
}

/// Return the first matching flat slot and the number of candidates checked.
fn first(
    mut word: impl FnMut(usize) -> u64,
    mut matches: impl FnMut(usize) -> bool,
) -> (Option<usize>, usize) {
    let mut checked = 0;
    for w in 0..WORDS {
        let mut bits = word(w);
        while bits != 0 {
            let i = w * 64 + bits.trailing_zeros() as usize;
            checked += 1;
            if matches(i) {
                return (Some(i), checked);
            }
            bits &= bits - 1;
        }
    }
    (None, checked)
}

/// The old lookup decides whenever requested, and for null test inputs outside the live object's contract.
pub fn registered(object: Opaque, old: impl FnOnce() -> Option<(Gun, u32, u32)>) -> Option<(Gun, u32, u32)> {
    let mode = CUT.mode();
    if mode == 0 || object.is_null() {
        return old();
    }
    let timer = CUT.proof.sample();
    let (found, checked) = first(
        |i| OCCUPIED.at(i),
        |i| {
            let gun = c_api::sample(i / SLOTS, i % SLOTS);
            gun.fields().object.get() == object
                && x4::Address::new(object.value()).offset(component::RUNTIME_ID.offset).load_plain::<u64>()
                    == gun.fields().id.get()
        },
    );
    let saved = found.map_or(SIZE, |i| i + 1).saturating_sub(checked) as u64;
    if mode == VERIFY {
        let answer = CUT.proof.reference(timer.is_some(), old);
        let was = answer.map(|(_, actor, slot)| (actor as usize - 1) * SLOTS + slot as usize - 1);
        CUT.note(saved, Some(found == was));
        return answer;
    }
    CUT.note(saved, None);
    found.map(|i| (c_api::sample(i / SLOTS, i % SLOTS), (i / SLOTS + 1) as u32, (i % SLOTS + 1) as u32))
}

/// Reject a missing Move entry. Rebuild only after the fixed and randomized reference checks.
pub fn command(lua: &mut Lua) -> i32 {
    CUT.command(lua, || {
        if c_api::INSTALLED.get() == 0 || !self_check() {
            return false;
        }
        OCCUPIED.set(build(|i| !c_api::sample(i / SLOTS, i % SLOTS).fields().object.get().is_null()));
        true
    })
}

/// Compare empty, full, boundary, duplicate and pseudorandom sparse fixture tables with the full search.
/// The high byte stands for the runtime ID, the low byte for the pointer, zero for a vacant slot.
fn self_check() -> bool {
    let mut seed = 0x4d4f_5645u64;
    let mut table = [0u16; SIZE];
    for trial in 0..96 {
        for (i, entry) in table.iter_mut().enumerate() {
            seed = seed.wrapping_mul(6364136223846793005).wrapping_add(1);
            *entry = match trial {
                0 => 0,
                1 => 1,
                2 if [0, 63, 64, SIZE - 1].contains(&i) => 0x101,
                2 => 0,
                _ if seed >> 61 == 0 => ((seed >> 32) as u16 & 0x030f) | 1,
                _ => 0,
            };
        }
        let bits = build(|i| table[i] != 0);
        for target in [1, 3, 0x101, 0x303, 0xffff] {
            let old = table.iter().position(|value| *value == target);
            let (new, reads) = first(|i| bits[i], |i| table[i] == target);
            if old != new || reads > old.map_or(SIZE, |i| i + 1) {
                return false;
            }
        }
    }
    true
}

// Native test entry only, no gate method or state change.
x4::c_api_function!([] x4move test_samples() -> i32 = i32::from(self_check()));
