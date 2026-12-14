//! Put a wire record into exactly one future frame, checking echoes against our own pending proposals.
use x4::CText;

use super::c_api as c;
use super::presence_resolve::present;
use super::record_decode::record;
use super::types::{LOCAL_RING, Packet, RING, WIRE};

/// Recover the capture tick from its low word, then require a future frame within the staging ring.
fn window(now: u64, low: u16) -> Option<(u64, u64)> {
    let age = u64::from((now as u16).wrapping_sub(low));
    let capture = now.checked_sub(age)?;
    let apply = capture.wrapping_add(u64::from(c::delay.get()));
    if capture == 0 || apply <= now || apply >= now.wrapping_add(RING) {
        c::count_late();
        c::set_stage(CText::of(c"late_record"));
        return None;
    }
    Some((capture, apply))
}

/// During journal replay the original local proposals need not be available.
fn echo_matches(capture: u64, packet: &Packet) -> bool {
    for i in 0..LOCAL_RING {
        if c::replay.get() == 0
            && c::local_used(i) != 0
            && c::local_capture(i) == capture
            && c::local_packet(i) != *packet
        {
            return false;
        }
    }
    true
}

/// Refuse to displace a different pending frame. A repeat of a slot must match all 28 bytes.
fn store(index: usize, now: u64, apply: u64, packet: &Packet) -> bool {
    let entry = (apply % RING) as usize;
    let bit = 1 << index;
    if c::staged_tick(entry) != apply {
        if c::staged_mask(entry) != 0 && c::staged_tick(entry) > now {
            c::set_stage(CText::of(c"ring_conflict"));
            return false;
        }
        c::clear_entry(entry);
        c::set_staged_tick(entry, apply);
    }
    if c::staged_mask(entry) & bit != 0 {
        return c::staged_packet(entry, index) == *packet;
    }
    c::write_packet(entry, index, packet);
    c::add_staged(entry, bit);
    c::count_staged();
    true
}

/// Validate the stream and slot before reading any bytes at the caller's address.
pub fn stage(slot: u32, input: impl FnOnce() -> Packet, now: u64) -> bool {
    if c::armed.get() == 0
        || c::source.get() != WIRE
        || slot == 0
        || slot > c::slot_count.get()
        || c::stock.get() & (1 << (slot - 1)) != 0
    {
        return false;
    }
    let packet = input();
    let Some(record) = record(&packet) else {
        return false;
    };
    let Some((capture, apply)) = window(now, record.capture16) else {
        return false;
    };
    if !present(slot, capture) {
        c::set_stage(CText::of(c"absent_record"));
        return false;
    }
    if slot == c::own_slot() && !echo_matches(capture, &packet) {
        c::set_stage(CText::of(c"echo_mismatch"));
        return false;
    }
    store((slot - 1) as usize, now, apply, &packet)
}

/// Free applied local proposals and sum the actual used words, including any noncanonical values.
pub fn pending(tick: u64) -> u32 {
    let mut count = 0u32;
    for i in 0..LOCAL_RING {
        if c::local_used(i) != 0 && c::local_apply(i) <= tick {
            c::free_local(i);
        }
        count = count.wrapping_add(c::local_used(i));
    }
    count
}
