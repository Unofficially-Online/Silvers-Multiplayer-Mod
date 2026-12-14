//! The wire, every client: a received part's check (C's uibuild_event_ok), a batch's parts reassembled in the
//! probe's frame and checked whole by the batch walk (uibuild_part), and a Lua record's answer, after the Lua core ran
//! it, folded into the batch's hash (uibuild_lua_done).
use core::sync::atomic::Ordering::SeqCst;

use x4::CText;

use super::state::STATE;
use super::types::{
    FAMILIES, HASH_SEED, HEAD, OP_PART, PART_HEAD, PARTS_MAX, RX_IDLE, RX_LUA, RX_PARTS, RX_READY, Rx, SLOTS,
};
use super::{batch_check, c_api, record_apply};

/// A received event `op` of `data`: true when it is this family's well-formed part; else `why` is "ui_build".
pub fn event_ok(op: u32, data: &[u8], why: &mut CText) -> bool {
    if op != OP_PART
        || c_api::families() & FAMILIES == 0
        || data.len() <= PART_HEAD
        || data[2] == 0
        || usize::from(data[2]) > PARTS_MAX
        || data[1] >= data[2]
    {
        *why = CText::of(c"ui_build");
        return false;
    }
    true
}

/// The outcome of one part.
pub enum Part {
    /// The batch is whole and checked (1).
    Whole,
    /// More parts to come (0).
    More,
    /// The batch was torn and dropped, the same on every client (-1).
    Torn,
    /// Stop: malformed (-2).
    Stop,
}

/// One part from slot `slot` (1-based), in the slot's order; `why` gets the reason of a drop or a stop.
pub fn part(slot: u32, data: &[u8], why: &mut CText) -> Part {
    if !(1..=SLOTS as u32).contains(&slot) || STATE.armed.get() == 0 || !event_ok(OP_PART, data, why) {
        if why.is_null() {
            *why = CText::of(c"ui_build");
        }
        return Part::Stop;
    }
    let index = slot as usize - 1;
    STATE.parts_in.fetch_add(1, SeqCst);
    let stored = STATE.rx.with_mut(|rx| part_store(&mut rx[index], data));
    match stored {
        Err(reason) => {
            *why = CText::of(reason.why);
            return reason.outcome;
        }
        Ok(false) => return Part::More,
        Ok(true) => {}
    }
    if !batch_check::batch_ok(c_api::rx_address(index), why) {
        STATE.rx.with_mut(|rx| rx[index].state = RX_IDLE);
        return Part::Stop;
    }
    let hash = c_api::batch_hash(index, HASH_SEED ^ u64::from(slot));
    STATE.rx.with_mut(|rx| batch_ready(&mut rx[index], hash));
    STATE.batches_in.fetch_add(1, SeqCst);
    Part::Whole
}

/// Why a part was not taken.
struct Refused {
    /// The part's outcome.
    outcome: Part,
    /// The reason given.
    why: &'static core::ffi::CStr,
}

/// The part into slot `x`'s batch: Ok(true) when it was the last, Ok(false) when more come, Err a drop or a stop.
fn part_store(x: &mut Rx, data: &[u8]) -> Result<bool, Refused> {
    let (seq, index, count) = (data[0], data[1], data[2]);
    let length = data.len() - PART_HEAD;
    if x.state == RX_READY || x.state == RX_LUA {
        return Err(Refused { outcome: Part::Stop, why: c"ui_build_overlap" });
    }
    if index == 0 {
        if x.state == RX_PARTS {
            STATE.torn.fetch_add(1, SeqCst);
        }
        x.state = RX_PARTS;
        x.seq = seq;
        x.count = count;
        x.next = 0;
        x.length = 0;
    } else if x.state != RX_PARTS || seq != x.seq || index != x.next || count != x.count {
        if x.state == RX_PARTS {
            STATE.torn.fetch_add(1, SeqCst);
        }
        x.state = RX_IDLE;
        return Err(Refused { outcome: Part::Torn, why: c"torn" });
    }
    let have = x.length as usize;
    if length > x.buf.len() - have {
        return Err(Refused { outcome: Part::Stop, why: c"ui_build_batch" });
    }
    x.buf[have..have + length].copy_from_slice(&data[PART_HEAD..]);
    x.length += length as u32;
    x.next = x.next.wrapping_add(1);
    Ok(x.next >= x.count)
}

/// Slot `x`'s whole, checked batch made ready to run from its first record, with its hash.
fn batch_ready(x: &mut Rx, hash: u64) {
    x.state = RX_READY;
    x.at = HEAD as u32;
    x.record = 0;
    x.records = u32::from(x.buf[1]);
    x.strings = 0;
    x.pool_length = 0;
    x.results = [0; _];
    x.ran = [0; _];
    x.hash = hash;
}

/// The Lua core ran slot `slot`'s Lua record (`ok`): its answer joins the batch's hash; false when the slot has no
/// Lua record out.
pub fn lua_done(slot: u32, ok: bool) -> bool {
    if !(1..=SLOTS as u32).contains(&slot) {
        return false;
    }
    let index = slot as usize - 1;
    let ran: u8 = if ok { 1 } else { 3 };
    let record = STATE.rx.with_mut(|rx| {
        let x = &mut rx[index];
        if x.state != RX_LUA {
            return None;
        }
        let record = x.record as usize;
        x.record += 1;
        x.ran[record] = ran;
        x.results[record] = u64::from(ok);
        Some(record)
    });
    if record.is_none() {
        return false;
    }
    record_apply::fold(c_api::rx_address(index), u64::from(ok), u32::from(ran));
    STATE.lua_records.fetch_add(1, SeqCst);
    STATE.rx.with_mut(|rx| rx[index].state = RX_READY);
    true
}
