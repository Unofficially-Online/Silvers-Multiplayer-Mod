//! The census (diagnostic, counted only): in an open window, the lookup's callers other than the refresh, on
//! threads other than the Gravidar thread, counted by (caller's 9.00 RVA, thread class).
use x4::{Address, Ordering};

use super::c_api;
use super::state::STATE;
use super::types::CENSUS;

/// The census slot of an RVA: a multiplicative hash (C's `(rva * 0x9e3779b1u) >> 7`, cut to 32 bits).
const CENSUS_HASH: u64 = 0x9e37_79b1;
/// The census key's bits below the RVA: the thread class.
const CLASS_BITS: u32 = 3;

/// This thread is the Gravidar thread: its TLS slot 0 is the one found at install (C's gshadow_on_gthread).
fn on_gravidar_thread() -> bool {
    let gthread = STATE.watch.gthread.get();
    if gthread.is_null() {
        return false;
    }
    let slots = x4::tls::slot_array();
    !slots.is_null() && slots.load_plain::<Address>() == gthread
}

/// One lookup through the entry hook in an open window: counted as the Gravidar thread's own, or as a foreign
/// caller in the census (C's gshadow_note).
pub fn note(caller: usize, unit: Address) {
    let watch = &STATE.watch;
    watch.entry_calls.fetch_add(1, Ordering::SeqCst);
    if on_gravidar_thread() {
        watch.own.fetch_add(1, Ordering::SeqCst);
        return;
    }
    let vtable = if unit.is_null() { Address::NULL } else { unit.load_plain::<Address>() };
    let active = !unit.is_null() && vtable == STATE.active_vt.get();
    watch.foreign.fetch_add(1, Ordering::SeqCst);
    if active {
        watch.foreign_active.fetch_add(1, Ordering::SeqCst);
    }
    let rva = c_api::caller_rva(caller);
    let key = ((rva << CLASS_BITS) | u64::from(c_api::thread_class())).wrapping_add(1) as i64;
    let mut h = ((rva.wrapping_mul(CENSUS_HASH) >> 7) as u32) & (CENSUS as u32 - 1);
    for _probe in 0..CENSUS {
        let slot = &watch.census[h as usize];
        let seen = match slot.key.compare_exchange(0, key, Ordering::SeqCst, Ordering::SeqCst) {
            Ok(old) | Err(old) => old,
        };
        if seen == 0 || seen == key {
            slot.calls.fetch_add(1, Ordering::SeqCst);
            if active {
                slot.active.fetch_add(1, Ordering::SeqCst);
            }
            return;
        }
        h = (h + 1) & (CENSUS as u32 - 1);
    }
    watch.census_full.fetch_add(1, Ordering::SeqCst);
}
