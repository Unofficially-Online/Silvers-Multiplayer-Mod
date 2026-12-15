//! This tick's section of the queued events that fit (C's uirep_take, ui_replay/section.h).
use x4::Ordering;

use super::c_api;
use super::events_push::queue_index;
use super::refusals_note;
use super::state::STATE;
use super::types::{EVENT_FIT, EVENTS_MAX, HEAD, VERSION};

/// Drop the queue's head event.
fn drop_head() {
    STATE.queue_head.set(queue_index(STATE.queue_head.get(), 1) as u32);
    STATE.queue_count.drop_one();
}

/// Write this tick's section into `out` (at most `out.len()` bytes, the budget): its length, 0 = nothing this tick
/// (an empty queue, this slot absent at `tick`, or no room).
pub fn take(tick: u64, out: &mut [u8]) -> u32 {
    let budget = out.len();
    // a hold nobody closed goes out as it is (presentation/ui/menus/ui_bulk)
    c_api::bulk_take_check(tick);
    if STATE.queue_count.get() == 0 {
        return 0;
    }
    if !c_api::own_slot_present(tick) {
        // absent (hot join): queued until the handover
        STATE.waits.fetch_add(1, Ordering::SeqCst);
        return 0;
    }
    // an event at the head that no tick has room for is given up, with a refusal row, instead of holding
    // everything behind it for good
    while STATE.queue_count.get() != 0
        && usize::from(STATE.queue.at(STATE.queue_head.get() as usize).length) > EVENT_FIT
    {
        let head = STATE.queue.at(STATE.queue_head.get() as usize);
        refusals_note::note(refusals_note::op_name(u32::from(head.op)), x4::CText::of(c"never_fits"));
        drop_head();
    }
    if STATE.queue_count.get() == 0 {
        return 0;
    }
    let (mut at, mut count) = (HEAD, 0usize);
    while count < STATE.queue_count.get() as usize && count < EVENTS_MAX {
        let event = STATE.queue.at(queue_index(STATE.queue_head.get(), count));
        let length = usize::from(event.length);
        if at + 2 + length > budget {
            break;
        }
        out[at] = event.op;
        out[at + 1] = event.length;
        out[at + 2..at + 2 + length].copy_from_slice(&event.data[..length]);
        at += 2 + length;
        count += 1;
    }
    if count == 0 {
        STATE.waits.fetch_add(1, Ordering::SeqCst);
        return 0;
    }
    out[0] = VERSION;
    out[1] = tick as u8;
    out[2] = (tick >> 8) as u8;
    out[3] = count as u8;
    STATE.queue_head.set(queue_index(STATE.queue_head.get(), count) as u32);
    STATE.queue_count.set(STATE.queue_count.get() - count as u32);
    STATE.taken.fetch_add(count as i64, Ordering::SeqCst);
    at as u32
}
