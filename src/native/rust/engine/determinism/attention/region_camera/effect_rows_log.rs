//! The effect deferral rows (C's rc_effect_note, rc_effect_creator (stub 3), rc_effect_row): every effect X4
//! creates through the redirected creator is noted (its owner's key, its delay, its shot time against the
//! thread's time, the thread's random word) into a ring of 65,536 rows, then X4 creates it. Diagnostic only:
//! the row is written without a lock (a reader may see a row being written, as in C); its place is taken by one
//! interlocked increment.
use core::ffi::c_int;

use x4::data::{component, thread_state};
use x4::{Address, Ordering, Row, gate, tls};

use super::c_api::{EffectRow, WORLD_KEY_NONE, world_key};
use super::state::STATE;
use super::types::EFFECT_ROWS;

/// An effect element's delay before it shows (float; element +0x68).
const ELEMENT_DELAY: usize = 0x68;
/// An effect context's owner (context +0x38).
const CONTEXT_OWNER: usize = 0x38;

/// Note one effect creation (C's rc_effect_note(element, context, time)).
pub fn note(element: u64, context: u64, time: u64) {
    let mut row = EffectRow { tick: gate::tick(), time, klass: WORLD_KEY_NONE as u8, ..EffectRow::default() };
    let block = tls::x4_block();
    let now = block_read::<u64>(block, thread_state::GAME_TIME);
    let word = now.and_then(|_| block_read::<u64>(block, thread_state::RNG_STATE));
    let delay = word.and_then(|_| Address::new(element as usize).offset(ELEMENT_DELAY).read::<u32>());
    match (now, word, delay) {
        (Some(now), Some(word), Some(delay)) => {
            row.now = now;
            row.word = word;
            row.delay = delay;
        }
        _ => {
            row.now = now.unwrap_or(0);
            row.word = word.unwrap_or(0);
            row.unreadable = 1;
        }
    }
    if context != 0 {
        let owner = Address::new(context as usize).offset(CONTEXT_OWNER).read::<usize>().unwrap_or(0);
        let runtime = if owner == 0 {
            0
        } else {
            Address::new(owner).offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0)
        };
        if runtime != 0 {
            let mut class = WORLD_KEY_NONE;
            row.key = world_key(runtime, &mut class);
            row.klass = class as u8;
        }
    }
    let delay = f32::from_bits(row.delay);
    let shot = f64::from_bits(time);
    let now = f64::from_bits(row.now);
    row.deferred = u8::from(row.unreadable == 0 && f64::from(delay) + shot > now);
    let index = STATE.effect_rows.fetch_add(1, Ordering::SeqCst);
    STATE.effect_ring.set_at((index as u64 % EFFECT_ROWS as u64) as usize, row);
}

/// A guarded read in this thread's X4 block; None without a block or when unreadable (C's tls[0] tests).
fn block_read<T: x4::mem::Plain>(block: Address, offset: usize) -> Option<T> {
    if block.is_null() { None } else { block.offset(offset).read::<T>() }
}

/// Effect row `index` as a status row (C's rc_effect_row): 0 when not written yet; "evicted" when overwritten.
pub fn effect_row(index: u64, row: &mut Row) -> c_int {
    let count = STATE.effect_rows.load(Ordering::SeqCst);
    if index as i64 >= count {
        return 0;
    }
    let ring = EFFECT_ROWS as i64;
    if count > ring && index < (count - ring) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = STATE.effect_ring.at((index % EFFECT_ROWS as u64) as usize);
    row.u64("index", index);
    row.u64("tick", r.tick);
    row.hex64("key", r.key);
    row.uint("klass", u32::from(r.klass));
    row.hex_digits("delay", r.delay, 8);
    row.hex64("time", r.time);
    row.hex64("now", r.now);
    row.uint("deferred", u32::from(r.deferred));
    row.uint("unreadable", u32::from(r.unreadable));
    row.hex64("word", r.word);
    row.end()
}
