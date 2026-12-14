//! Parse the saved ships and arm one piloting window before the first issued step.
use x4::{CText, os};

use super::c_api as c;
use super::record_decode::digit;
use super::types::{DELAY_MAX, DELAY_MIN, SCRIPT, SLOTS, SUPPRESS_LEAD, TICK_MAX, WIRE};

/// Parse exactly sixteen lowercase digits per ship. Earlier IDs stay in the output on a late refusal.
pub fn parse(text: c::Manifest, saved: &mut [u64]) -> Option<u32> {
    let mut offset = 0;
    for count in 0..=SLOTS as usize {
        let mut id = 0;
        for position in offset..offset + 16 {
            id = (id << 4) | u64::from(digit(text.byte(position))?);
        }
        if id == 0 || count == SLOTS as usize || saved[..count].contains(&id) {
            return None;
        }
        saved[count] = id;
        offset += 16;
        match text.byte(offset) {
            0 => return Some(count as u32 + 1),
            b',' => offset += 1,
            _ => return None,
        }
    }
    None
}

/// A wire record must reach staging before its apply step, allowing for early capture.
pub fn covers(source: u32, delay: u32, lookahead: u32) -> bool {
    if source != WIRE {
        return true;
    }
    let minimum = DELAY_MIN - u32::from(c::early() != 0);
    delay >= minimum.wrapping_add(lookahead)
}

/// The arguments shared by validation, a UI reload and a fresh arm.
pub struct Window {
    /// Script or admitted wire records.
    pub source: u32,
    /// Ticks between capture and application.
    pub delay: u32,
    /// First application tick.
    pub start: u64,
    /// Last application tick.
    pub stop: u64,
    /// Whether to park the local controls.
    pub suppress: u32,
}

impl Window {
    /// Accept a script without delay, or a wire stream with room before the first apply tick.
    pub fn valid(&self, count: u32) -> bool {
        if !(1..=SLOTS).contains(&count)
            || self.suppress > 1
            || self.stop < self.start
            || self.stop > TICK_MAX
            || self.start < SUPPRESS_LEAD + 2
        {
            return false;
        }
        match self.source {
            SCRIPT => self.delay == 0,
            WIRE => (DELAY_MIN..=DELAY_MAX).contains(&self.delay) && self.start > u64::from(self.delay),
            _ => false,
        }
    }

    /// The UI can reload after the boot checks have ceased to hold.
    fn same(&self, saved: &[u64]) -> bool {
        saved.len() == c::slot_count.get() as usize
            && self.source == c::source.get()
            && self.delay == c::delay.get()
            && self.start == c::start.get()
            && self.stop == c::stop.get()
            && self.suppress == c::suppress.get()
            && saved.iter().enumerate().all(|(i, &id)| id == c::saved_id(i))
    }

    /// Validate all arguments before examining the armed flag or changing any state.
    pub fn arm(&self, manifest: c::Manifest) -> bool {
        let mut saved = [0; SLOTS as usize];
        let Some(count) = parse(manifest, &mut saved) else {
            return false;
        };
        if !self.valid(count) || !covers(self.source, self.delay, c::lookahead()) {
            return false;
        }
        let ships = &saved[..count as usize];
        if c::armed.get() != 0 {
            return self.same(ships) && c::running() != 0;
        }
        if !can_arm() {
            return false;
        }
        reset();
        for (i, &id) in ships.iter().enumerate() {
            c::set_saved_id(i, id);
        }
        c::slot_count.set(count);
        c::source.set(self.source);
        c::delay.set(self.delay);
        c::start.set(self.start);
        c::stop.set(self.stop);
        c::suppress.set(self.suppress);
        c::clear_provider();
        c::held.set(0);
        c::armed.set(1);
        c::set_stage(CText::of(c"armed"));
        true
    }
}

/// The request entry must be free, with pathing and world identity installed on the boot UI thread.
fn can_arm() -> bool {
    c::running() != 0
        && c::boot_mode() != 0
        && c::phase() == 0
        && c::issued() == 0
        && os::thread_id() == c::ui_thread()
        && c::has_thunk() != 0
        && c::path_installed() != 0
        && c::path_options() & 1 != 0
        && c::identity_installed() != 0
        && c::request_enabled() == 0
        && c::entry_owner() == 0
}

/// Clear the staging and proposal rings and drop diagnostics, keeping absence and handover state.
fn reset() {
    c::clear_slots();
    c::clear_staged();
    c::clear_locals();
    c::dropped.set(0);
    c::clear_drop_ticks();
    c::clear_drop_skips();
    c::clear_highway_ticks();
    c::highway_first.set(0);
    c::highway_slot.set(0);
}
