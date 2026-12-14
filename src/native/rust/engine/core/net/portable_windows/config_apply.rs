//! Decode the fixture contract before asking whether the gate can be armed.
use x4::os;

use super::types::{ACTORS, Identity, MANIFEST_BYTES, RATE, TICK_LIMIT};
use super::{c_api as c, hold_read, x4_needs};

/// Only the lower-case spelling is valid on this wire.
fn digit(byte: u8) -> Option<u8> {
    match byte {
        b'0'..=b'9' => Some(byte - b'0'),
        b'a'..=b'f' => Some(byte - b'a' + 10),
        _ => None,
    }
}

/// Stop on the first bad digit and publish only complete pairs.
pub fn decode(length: usize, read: impl Fn(usize) -> u8, mut write: impl FnMut(usize, u8)) -> Option<()> {
    for i in (0..length).step_by(2) {
        let byte = (digit(read(i))? << 4) | digit(read(i + 1))?;
        write(i / 2, byte);
    }
    Some(())
}

/// Decode the exact number of digit pairs for the contract or a saved ID.
fn decode_array<const N: usize>(text: &[u8]) -> Option<[u8; N]> {
    let mut bytes = [0; N];
    decode(2 * N, |i| text[i], |i, byte| bytes[i] = byte)?;
    Some(bytes)
}

/// Keep the original slot for the expected ship and faction while sorting by saved ID.
fn identities(manifest: &[u8]) -> Option<[Identity; ACTORS]> {
    let mut ids = [Identity::default(); ACTORS];
    for (i, entry) in manifest.chunks(17).enumerate() {
        let bytes = decode_array(entry)?;
        if i + 1 < ACTORS && entry[16] != b',' {
            return None;
        }
        let saved = u64::from_be_bytes(bytes);
        if saved == 0 {
            return None;
        }
        let position = ids[..i].partition_point(|id| id.saved <= saved);
        if position != 0 && ids[position - 1].saved == saved {
            return None;
        }
        ids.copy_within(position..i, position + 1);
        ids[position] = Identity { saved, slot: i as u32 + 1, ..Identity::default() };
    }
    Some(ids)
}

/// Only the boot UI can install the first configuration, before identity imports start.
fn can_arm() -> bool {
    c::tick_rate() == RATE
        && c::active() != 0
        && c::boot_mode() != 0
        && c::boot_phase() == 0
        && c::issued() == 0
        && c::pair() != 0
        && os::thread_id() == c::ui_thread()
        && c::identity_installed() != 0
        && c::identity_count() == 0
        && hold_read::pins()
        && x4_needs::actor_code()
}

/// Reconfiguration compares the original strings and tick limit even after boot.
pub fn configure(manifest: &[u8], contract: &[u8], last: u32) -> bool {
    if manifest.len() != MANIFEST_BYTES || contract.len() != 64 || !(1..=TICK_LIMIT).contains(&last) {
        return false;
    }
    let Some(digest) = decode_array(contract) else {
        return false;
    };
    let Some(ids) = identities(manifest) else {
        return false;
    };
    if c::configured.get() != 0 {
        return c::limit.get() == last && c::matches(manifest, contract);
    }
    if !can_arm() || !c::allocate_index() {
        return false;
    }
    c::publish(&ids, &digest, manifest, contract);
    c::limit.set(last);
    c::stage(c"configured");
    c::configured.set(1);
    true
}
