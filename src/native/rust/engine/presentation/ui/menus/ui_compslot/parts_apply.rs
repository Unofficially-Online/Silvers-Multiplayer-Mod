//! A press is replayed in its player's scope. Player one's entry follows the real animation.
//! Other entries reach rest at the same tick because the engine never ends their animations.
use x4::{Address, CText};

use super::c_api;
use super::state::{STATE, bump};

pub use super::x4_needs::{DOOR, ENTRY, HASH, RECORDS, SIZE, TEMPLATE, TIMES, TRIGGER};

/// Only these classes route through the part's connection.
pub fn is_part(class: u32) -> bool {
    matches!(class, TRIGGER | DOOR)
}

/// The engine multiplies before XOR and sign-extends each name byte.
fn name_hash(name: &[u8]) -> u64 {
    name.iter().fold(0x811c9dc5u64, |hash, &c| hash.wrapping_mul(0x1000193) ^ (c as i8 as i64 as u64))
}

/// Lower bound in the component's template. A missing or unreadable record refuses this press.
fn find(component: Address, name: &[u8]) -> Option<Address> {
    if component.is_null() || name.is_empty() {
        return None;
    }
    let hash = name_hash(name);
    let template = component.offset(TEMPLATE).read::<Address>()?;
    if template.is_null() {
        return None;
    }
    let begin = template.offset(RECORDS).read::<Address>()?;
    let end = template.offset(RECORDS + 8).read::<Address>()?;
    if begin.is_null() || end < begin {
        return None;
    }
    let count = (end.value() - begin.value()) / SIZE;
    let mut low = 0;
    let mut high = count;
    while low < high {
        let mid = low + (high - low) / 2;
        let key = begin.offset(mid * SIZE + HASH).read::<u64>()?;
        if key < hash {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    let at = begin.offset(low * SIZE);
    (low < count && at.offset(HASH).read::<u64>() == Some(hash)).then_some(at)
}

/// Look up the simulation record using the event's connection name.
pub fn record(component: Address, name: CText) -> Address {
    name.bytes().and_then(|bytes| find(component, bytes)).unwrap_or(Address::NULL)
}

/// State words are stored as native, possibly unaligned integers.
pub fn entry_int(entry: Address, at: u32) -> i32 {
    entry.offset(at as usize).load_plain()
}

/// Set a state word without assuming alignment.
pub fn entry_set(entry: Address, at: u32, value: i32) {
    entry.offset(at as usize).store_plain(value);
}

/// The end state of each motion.
pub(super) fn rest(state: i32) -> i32 {
    match state {
        3 => 4,
        1 => 2,
        other => other,
    }
}

/// End any queued animation and invalidate its times.
pub fn entry_rest(entry: Address, state: i32) {
    entry.offset(ENTRY).store_plain(state);
    entry.offset(ENTRY + 4).store_plain(0i32);
    entry.offset(ENTRY + 8).store_plain(0i32);
    entry.offset(TIMES).store_plain(-1.0f64);
    entry.offset(TIMES + 8).store_plain(-1.0f64);
}

/// Copy only the three words and two animation times the engine tracks on player one.
fn transfer(own: Address, reference: Address) {
    reference.offset(ENTRY).store_plain(own.offset(ENTRY).load_plain::<[u8; 12]>());
    reference.offset(TIMES).store_plain(own.offset(TIMES).load_plain::<[u8; 16]>());
}

/// All other players need the same resting state, including a player who did not press.
fn finish(p1: Address, own: Address, first: Address, component: Address, link: Address) {
    let reference = if first.is_null() { own } else { first };
    let state = rest(entry_int(own, ENTRY as u32));
    if own != reference {
        transfer(own, reference);
    }
    if own != reference || first.is_null() {
        entry_rest(own, state);
    }
    for k in 1..=c_api::SLOTS {
        let player = if k == 1 { p1 } else { c_api::part_player(k) };
        if player.is_null() {
            continue;
        }
        let entry = c_api::part_entry(player, component, link);
        if !entry.is_null() && entry != reference && entry != own {
            entry_rest(entry, state);
        }
    }
}

/// Apply the toggle to the acting player, using player one only if that player has no entry. `name` is the
/// event's connection name (C's pflift_press: X4LS_LIFT_MODULE's platform controls), NULL when unknown.
pub fn press(mut presser: Address, p1: Address, component: Address, link: Address, name: CText) -> CText {
    c_api::part_pressed_add();
    if c_api::part_docked(component, link) == 0 {
        c_api::part_undocked_add();
        return CText::of(c"undocked");
    }
    let mut own = c_api::part_entry(presser, component, link);
    let first = if p1.is_null() {
        Address::NULL
    } else if p1 == presser {
        own
    } else {
        c_api::part_entry(p1, component, link)
    };
    if own.is_null() && !first.is_null() {
        own = first;
        presser = p1;
        c_api::part_p1_add();
    }
    if own.is_null() {
        c_api::part_none_add();
        return CText::of(c"no_entry");
    }
    let reference = if first.is_null() { own } else { first };
    let mut state = entry_int(reference, ENTRY as u32);
    if matches!(state, 1 | 3) {
        if !first.is_null() {
            c_api::part_moving_add();
            return CText::of(c"moving");
        }
        state = rest(state);
        c_api::part_ended_add();
    }
    if !matches!(state, 2 | 4) {
        c_api::part_none_add();
        return CText::of(c"state");
    }
    if c_api::can_toggle() == 0 {
        c_api::part_none_add();
        return CText::of(c"toggle");
    }
    if own != reference || first.is_null() {
        entry_rest(own, state);
    }
    if c_api::toggle(presser, component, link) == 0 {
        return CText::of(c"fault");
    }
    c_api::lift_press(presser, component, own, name);
    finish(p1, own, first, component, link);
    if c_api::group_after_on() != 0 {
        super::groups_settle::after_press(component, link);
    }
    c_api::part_toggled_add();
    CText::NULL
}

/// A guest may send platform events only from its walking controller's active scope.
pub fn run(slot: u32, component: Address, name: CText) -> CText {
    let link = if c_api::has_record_test() != 0 {
        c_api::record_test(component, name)
    } else {
        record(component, name)
    };
    if link.is_null() {
        bump(&STATE.counts.stale);
        return CText::of(c"record");
    }
    if slot >= 2 && (c_api::scope_slot() != slot || c_api::walking_fpc(slot).is_null()) {
        bump(&STATE.counts.stale);
        return CText::of(c"scope");
    }
    let refused = press(c_api::part_player(slot), c_api::part_player(1), component, link, name);
    bump(if refused.is_null() { &STATE.counts.applied } else { &STATE.counts.stale });
    refused
}

#[cfg(test)]
/// Motion, record ordering and the two allowed action classes.
mod tests {
    use super::{DOOR, TRIGGER, is_part, name_hash, rest};

    /// Only moving entries advance. Resting entries and unknown states remain unchanged.
    #[test]
    fn only_motion_advances() {
        assert_eq!([0, 1, 2, 3, 4, 5].map(rest), [0, 2, 2, 4, 4, 5]);
        assert!(is_part(TRIGGER) && is_part(DOOR) && !is_part(0));
    }

    /// Connection lookup uses a signed byte and a 64-bit product.
    #[test]
    fn hash_matches_template_order() {
        let seed = 0x811c9dc5u64 * 0x1000193;
        assert_eq!(name_hash(&[255]), !seed);
        assert_eq!(name_hash(b"a"), seed ^ 97);
        assert_ne!(name_hash(b"Connection07"), name_hash(b"Connection08"));
    }
}
