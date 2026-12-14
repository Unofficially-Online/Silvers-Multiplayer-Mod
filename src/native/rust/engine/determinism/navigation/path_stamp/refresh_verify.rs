//! 'check': the whole walk's refresh, compared with what the plain pass took the controller for
//! (C: pstamp_check_refresh).
use x4::Address;
use x4::c::Opaque;
use x4::data::{navigation_controller, pathing_state};

use super::kind_resolve::kind_of;
use super::state::{STATE, TABLES};
use super::types::{COMPARE_BYTES, ENTRY_BYTES, EVENT_BYTES, Kind};

/// The bank's event bytes and transition entry of a controller, as one record (zero where a pointer is unset).
fn bank_marks(state: Address, entry: Address, bank: u32) -> [u8; EVENT_BYTES + ENTRY_BYTES] {
    let mut marks = [0u8; EVENT_BYTES + ENTRY_BYTES];
    if !state.is_null() {
        let event = state
            .offset(
                bank as usize * pathing_state::BANK_SIZE as usize + pathing_state::APPROACHING_WAYPOINT_TIME,
            )
            .load_plain::<[u8; EVENT_BYTES]>();
        marks[..EVENT_BYTES].copy_from_slice(&event);
    }
    if !entry.is_null() {
        let transition = entry.offset(bank as usize * ENTRY_BYTES).load_plain::<[u8; ENTRY_BYTES]>();
        marks[EVENT_BYTES..].copy_from_slice(&transition);
    }
    marks
}

/// Count where the listed place or the kind differs from what the whole walk finds at controller `c`.
fn place_check(c: Address) -> Kind {
    let at = STATE.step.check_at.get();
    STATE.step.check_at.set(at.wrapping_add(1));
    let listed = at < STATE.step.count.get() && TABLES.seen.at(at as usize) == c;
    let kind = kind_of(c, STATE.step.now.get(), STATE.step.bank.get());
    STATE.counts.checks.bump();
    if !listed {
        STATE.counts.check_list.bump();
    } else if kind.byte() != TABLES.kinds.at(at as usize) {
        STATE.counts.check_kind.bump();
    }
    kind
}

/// The comparing refresh: X4's refresh of `c`, and a count when it stored what the plain stamp would not.
pub fn check_refresh(c: Address) {
    let kind = place_check(c);
    let state = c.offset(navigation_controller::STATE_SLOTS).load_plain::<Address>();
    let entry = c.offset(navigation_controller::TRANSITIONS).load_plain::<Address>();
    let bank = STATE.step.bank.get();
    let marks_before = bank_marks(state, entry, bank);
    let mut before = c.load_plain::<[u8; COMPARE_BYTES]>();
    STATE.step.check_original.get().expect("check_original")(Opaque::of_value(c.value()));
    let marks_after = bank_marks(state, entry, bank);
    if kind == Kind::Event {
        return;
    }
    if kind == Kind::Plain {
        // The plain stamp's two stores, made on the copy.
        let time_at = navigation_controller::proposed::REFRESH_TIME;
        let bank_at = navigation_controller::REFRESHED_BANK;
        before[time_at..time_at + 8].copy_from_slice(&STATE.step.now.get().to_le_bytes());
        before[bank_at..bank_at + 4].copy_from_slice(&bank.to_le_bytes());
    }
    if before != c.load_plain::<[u8; COMPARE_BYTES]>() || marks_before != marks_after {
        STATE.counts.check_store.bump();
    }
}
