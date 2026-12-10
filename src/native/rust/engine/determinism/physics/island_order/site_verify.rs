//! Who holds the sort call, the pinned blocks (X4's call put back for the hash), our stub, and the tick check
//! (C: iorder_rel_to, iorder_call_state, iorder_pins_ok, iorder_stub_owned, iorder_owned, iorder_check).
use x4::data::jolt_contact_constraint_manager::proposed::function::QUICK_SORT_CONTACTS;
use x4::data::jolt_contact_constraint_manager::proposed::pin::{
    ADD_CONTACT_CONSTRAINT_STORE, COMPARE, SOLVE_DETERMINISTIC_BLOCK,
};
use x4::data::jolt_contact_constraint_manager::proposed::site::SOLVE_SORT_CONTACTS_CALL;
use x4::facts::Function;
use x4::image::address;
use x4::{Address, CText, Ordering};

use super::c_api;
use super::state::STATE;
use super::types::{CALL_BYTES, CALL_OPCODE, JUMP, PIN_COPY};

/// The pinned blocks in C's order: the deterministic block with the sort call, the comparator, the constraint
/// store.
const PINS: [Function; 3] = [SOLVE_DETERMINISTIC_BLOCK, COMPARE, ADD_CONTACT_CONSTRAINT_STORE];

/// The call's 9.00 RVA.
pub fn site_rva() -> u32 {
    SOLVE_SORT_CONTACTS_CALL.rva
}

/// The rel32 of the call at the site to `target` (C's iorder_rel_to: cut to 32 bits).
pub fn rel_to(target: Address) -> i32 {
    let end = address(site_rva()).value().wrapping_add(CALL_BYTES);
    (target.value() as i64).wrapping_sub(end as i64) as i32
}

/// The rel32 to X4's sort.
pub fn rel_to_sort() -> i32 {
    rel_to(address(QUICK_SORT_CONTACTS.rva))
}

/// The call: 0 to X4's sort, 1 to our stub, -1 anything else or unreadable (C's iorder_call_state).
pub fn call_state() -> i32 {
    let Some(now) = address(site_rva()).read::<[u8; CALL_BYTES]>() else {
        return -1;
    };
    if now[0] != CALL_OPCODE {
        return -1;
    }
    let d = i32::from_le_bytes([now[1], now[2], now[3], now[4]]);
    if d == rel_to_sort() {
        return 0;
    }
    if !STATE.stub.get().is_null() && d == rel_to(STATE.stub.get()) { 1 } else { -1 }
}

/// Every pinned block holds X4's bytes, our call's displacement read as X4's (C's iorder_pins_ok).
pub fn pins_ok() -> bool {
    let site = site_rva();
    PINS.iter().all(|pin| {
        let size = pin.size as usize;
        let mut copy = [0u8; PIN_COPY];
        if size > PIN_COPY || !address(pin.rva).read_into(&mut copy[..size]) {
            return false;
        }
        if site >= pin.rva && site + CALL_BYTES as u32 <= pin.rva + pin.size {
            if call_state() < 0 {
                return false;
            }
            let at = (site - pin.rva) as usize + 1;
            copy[at..at + 4].copy_from_slice(&rel_to_sort().to_le_bytes());
        }
        x4::mem::hash_ok_c(&copy[..size], pin.sha)
    })
}

/// The stub jumps to our sort (C's iorder_stub_owned; its first two bytes read as C's plain loads).
fn stub_owned() -> bool {
    let stub = STATE.stub.get();
    !stub.is_null()
        && stub.load_plain::<u8>() == JUMP[0]
        && stub.offset(1).load_plain::<u8>() == JUMP[1]
        && stub.offset(JUMP.len()).read::<usize>() == Some(c_api::sort_address())
}

/// Not installed, or the call is ours and the stub jumps to our sort (C's iorder_owned).
pub fn owned() -> bool {
    !STATE.installed.is_set() || (call_state() == 1 && stub_owned())
}

/// Refused at `why`: false.
fn fail(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    false
}

/// Every gate tick on the main thread: false (stop 215) after a failure, a trace failure, or when the call, the
/// stub or a block changed (C's iorder_check).
pub fn check() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return fail(c"unreadable");
    }
    if c_api::trace_failures() != 0 {
        return fail(c"trace");
    }
    let why = if !owned() {
        Some(c"site_changed")
    } else if !pins_ok() {
        Some(c"block_changed")
    } else {
        None
    };
    if let Some(why) = why {
        STATE.stage.set(CText::of(why));
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}
