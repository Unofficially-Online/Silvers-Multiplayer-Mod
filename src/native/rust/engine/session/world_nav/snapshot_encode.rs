//! The census's three preimages of a snapshot: timing, motion and raw bytes (C: world_nav_encode).
//! Explicit fields one after another, never struct padding, little-endian as on Windows.
use x4::Cell;
use x4::data::{navigation_controller, pathing_state};

use super::references_resolve::bank_references;
use super::snapshot_read::cursor;
use super::types::{
    BANK_BYTES, MOTION_BYTES, NAV_BYTES, NAV_REFRESH_BYTES, RAW_BYTES, Snapshot, TIMING_BYTES,
};

/// The flag bit a world-hash item gets when a bank references an ID the resolver did not know.
pub const UNRESOLVED_REFERENCE: u32 = 16;
/// The motion preimage's leading tag: the NavigationController vtable's RVA number, a version tag only.
const MOTION_KIND: u32 = navigation_controller::global::VTABLE.rva;
/// The stride of X4's vector rows in a bank.
const ROW_STRIDE: usize = 16;
/// Bytes of the x, y, z lanes of one vector row (the fourth lane is never read).
const LANES_BYTES: usize = 12;
/// The bank's vector rows the motion preimage takes: the pose's four rows, then the linear and angular velocity.
const MOTION_ROWS: [usize; 6] = [
    pathing_state::TRANSFORM,
    pathing_state::TRANSFORM + ROW_STRIDE,
    pathing_state::TRANSFORM + 2 * ROW_STRIDE,
    pathing_state::TRANSFORM + 3 * ROW_STRIDE,
    pathing_state::proposed::LINEAR_VELOCITY,
    pathing_state::proposed::ANGULAR_VELOCITY,
];
/// Bytes of the bank's flight-behaviour word the motion preimage takes.
const MODE_BYTES: usize = 4;
/// Bytes of the bank's approaching-waypoint time.
const ETA_BYTES: usize = 8;
/// Bytes of the bank's arrival bytes: arrived, then notified.
const ARRIVAL_BYTES: usize = 2;
/// Bytes of the controller's refresh time at the start of `nav`.
const REFRESH_TIME_BYTES: usize = 8;

/// A preimage filled from its start, one field after the other (C's memcpy at running offsets).
struct Preimage<'a> {
    /// The caller's buffer.
    out: &'a mut [u8],
    /// Where the next field goes.
    at: usize,
}

impl<'a> Preimage<'a> {
    /// A preimage over the caller's buffer, filled from byte 0.
    fn over(out: &'a mut [u8]) -> Self {
        Self { out, at: 0 }
    }

    /// Append bytes.
    fn bytes(&mut self, bytes: &[u8]) {
        self.out[self.at..self.at + bytes.len()].copy_from_slice(bytes);
        self.at += bytes.len();
    }

    /// Append a little-endian u32.
    fn u32(&mut self, value: u32) {
        self.bytes(&value.to_le_bytes());
    }

    /// Append a little-endian u64.
    fn u64(&mut self, value: u64) {
        self.bytes(&value.to_le_bytes());
    }
}

/// `len` bytes of a bank from `at`.
fn bank_field(bank: &[u8; BANK_BYTES], at: usize, len: usize) -> &[u8] {
    &bank[at..at + len]
}

/// The bank's approaching-waypoint time and its arrival bytes, as the timing and raw preimages take them.
fn bank_eta(preimage: &mut Preimage<'_>, bank: &[u8; BANK_BYTES]) {
    preimage.bytes(bank_field(bank, pathing_state::APPROACHING_WAYPOINT_TIME, ETA_BYTES));
    preimage.bytes(bank_field(bank, pathing_state::ARRIVED, ARRIVAL_BYTES));
}

/// The refreshed bank against the bank read this step: 0 the same, 1 the other, or "none yet" as it is.
fn relation(snapshot: &Snapshot) -> u32 {
    let cursor = cursor(snapshot);
    let none = navigation_controller::proposed::REFRESHED_BANK_NONE;
    if cursor == none {
        none
    } else if cursor == snapshot.links.read {
        0
    } else {
        1
    }
}

/// The timing preimage: attention, refresh, relation, parameters, then per role its bank's ETA, then per role
/// its pending entry (state, saved ID, count).
fn timing_encode(s: &Snapshot, roles: [usize; 2], timing: &mut [u8; TIMING_BYTES]) {
    let mut out = Preimage::over(timing);
    out.u32(s.links.attention);
    out.bytes(&s.nav[..REFRESH_TIME_BYTES]);
    out.u32(relation(s));
    out.bytes(&s.nav[NAV_REFRESH_BYTES..NAV_BYTES]);
    for p in roles {
        bank_eta(&mut out, &s.banks[p]);
    }
    for p in roles {
        out.bytes(&[s.states[p]]);
        out.u64(s.saved[p]);
        out.u64(s.pending[p][1]);
    }
}

/// The motion preimage: the tag, then per role its bank's vector rows, saved references, mode and layer bytes.
/// A reference the resolver did not know sets UNRESOLVED_REFERENCE in `flags` (only then is flags needed).
fn motion_encode(
    s: &Snapshot,
    roles: [usize; 2],
    motion: &mut [u8; MOTION_BYTES],
    flags: Option<&Cell<u32>>,
) {
    let mut out = Preimage::over(motion);
    out.u32(MOTION_KIND);
    for p in roles {
        let bank = &s.banks[p];
        for row in MOTION_ROWS {
            out.bytes(bank_field(bank, row, LANES_BYTES));
        }
        out.u64(s.bank_saved[p][0]);
        out.u64(s.bank_saved[p][1]);
        out.bytes(bank_field(bank, pathing_state::FLIGHT_BEHAVIOUR, MODE_BYTES));
        out.bytes(&[bank[pathing_state::MASS_TRAFFIC]]);
        for (reference, saved) in bank_references(bank).into_iter().zip(s.bank_saved[p]) {
            if reference != 0 && saved == 0 {
                let flags = flags.expect("flags");
                flags.set(flags.get() | UNRESOLVED_REFERENCE);
            }
        }
    }
}

/// The raw preimage: the selectors, `nav`, the pending entries, saved IDs and states, then per bank its ETA.
fn raw_encode(s: &Snapshot, raw: &mut [u8; RAW_BYTES]) {
    let mut out = Preimage::over(raw);
    out.u32(s.links.read);
    out.u32(s.links.write);
    out.bytes(&s.nav);
    for &value in s.pending.as_flattened() {
        out.u64(value);
    }
    for &saved in &s.saved {
        out.u64(saved);
    }
    out.bytes(&s.states);
    for bank in &s.banks {
        bank_eta(&mut out, bank);
    }
}

/// Pack the snapshot into the timing, motion and raw preimages, the bank read this step first, then the bank
/// written. Only after a capture: its selectors are 0 or 1.
pub fn snapshot_encode(
    snapshot: &Snapshot,
    timing: &mut [u8; TIMING_BYTES],
    motion: &mut [u8; MOTION_BYTES],
    raw: &mut [u8; RAW_BYTES],
    flags: Option<&Cell<u32>>,
) {
    let roles = [snapshot.links.read as usize, snapshot.links.write as usize];
    timing_encode(snapshot, roles, timing);
    motion_encode(snapshot, roles, motion, flags);
    raw_encode(snapshot, raw);
}
