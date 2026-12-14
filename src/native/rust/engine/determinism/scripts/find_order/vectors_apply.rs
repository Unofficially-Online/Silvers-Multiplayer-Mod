//! The component finds (find_ship, find_station ...): their candidate vector measured and, in mode sort, rewritten
//! in canonical order before X4's store reads it. UI thread (the kept C hook calls in, then tail-jumps to the store).
use x4::c::Reader;
use x4::data::find_component_action;
use x4::guard::{self, Filter};
use x4::{Address, image};

use super::c_api::{self, Lookup};
use super::calls_filter::filter_call;
use super::calls_log::log_call;
use super::order_compute::measure;
use super::state::{STATE, count, fail};
use super::types::{CALL_BYTES, MAX, mode, site};

/// Bytes of one vector word.
const WORD_BYTES: usize = 8;

/// The vector's three words (begin, end, capacity end) in one read; None when unreadable or not a vector of
/// aligned words.
fn read_head(vector: Address, reader: Reader) -> Option<[usize; 3]> {
    if vector.is_null() {
        return None;
    }
    let head = reader.read::<[usize; 3]>(vector)?;
    if head[1] < head[0] || head[2] < head[1] || (head[1] - head[0]) & 7 != 0 || head[0] & 7 != 0 {
        return None;
    }
    Some(head)
}

/// The kept candidates written over the vector's start and its end moved to their count; false when a write
/// faulted (C's __try block).
fn write_vector(vector: Address, begin: usize, kept: u32) -> bool {
    guard::catch(Filter::Any, || {
        let out = Address::new(begin);
        for i in 0..kept as usize {
            out.offset(i * WORD_BYTES).store_plain::<usize>(STATE.work.entries.at(i).pointer);
        }
        vector.offset(WORD_BYTES).store_plain::<usize>(begin + kept as usize * WORD_BYTES);
    })
    .is_ok()
}

/// Canonicalizes (sort) or measures (observe) one candidate vector; `back` is the hook's return address, `reader`
/// reads foreign memory, `lookup` maps a runtime ID to its portable key and kind. C's find_order_process.
pub fn apply_vector(back: usize, vector: Address, reader: Reader, lookup: Lookup) {
    count(&STATE.counters.calls);
    let expected = image::address(find_component_action::site::STORE_CALL.rva).offset(CALL_BYTES);
    if !filter_call(back, expected) {
        return;
    }
    let Some(head) = read_head(vector, reader) else {
        fail(&STATE.counters.unreadable);
        return;
    };
    let raw = ((head[1] - head[0]) / WORD_BYTES) as u64;
    if raw > MAX as u64 {
        fail(&STATE.counters.oversize);
        return;
    }
    if raw != 0 && !c_api::read_words(reader, Address::new(head[0]), raw as usize) {
        fail(&STATE.counters.unreadable);
        return;
    }
    let Some(m) = measure(raw as u32, reader, lookup) else {
        return;
    };
    if STATE.install.mode.get() == mode::SORT
        && (m.moved != 0 || m.duplicates != 0)
        && !write_vector(vector, head[0], m.count)
    {
        fail(&STATE.counters.unreadable);
        return;
    }
    log_call(raw as u32, &m, site::COMPONENT);
}
