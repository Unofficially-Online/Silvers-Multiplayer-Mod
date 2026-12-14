//! X4's call through a stub (C's pgone_call): X4's hand-over, or nothing while the universe's player is gone.
use x4::c::Opaque;
use x4::{Address, Ordering, Row, os};

use super::c_api;
use super::site_read::site;
use super::state::STATE;
use super::types::{CALL_BYTES, NOTES, SITES};

/// The EXIT_NOTE line's buffer.
const LINE: usize = 256;

/// Any thread. A player: counted, handed to X4. None: counted; the first NOTES skips write EXIT_NOTE
/// what=player_gone (the site by the return address, the objects' count) to the crash note.
pub fn call(player: Opaque, objects: Opaque, back: Address) {
    // DECLARED DEVIATION: a player while X4's hand-over is not set (never after install) is counted and
    // handed nowhere; C called through the null pointer (a fault).
    if !player.is_null() {
        STATE.passed.fetch_add(1, Ordering::SeqCst);
        if let Some(original) = STATE.original.get() {
            original(player, objects);
        }
        return;
    }
    let skipped = STATE.skipped.fetch_add(1, Ordering::SeqCst).wrapping_add(1);
    if skipped > NOTES {
        return;
    }
    let mut at = 0u32;
    for (i, call_site) in SITES.iter().enumerate() {
        if back.value() == site(i).value().wrapping_add(CALL_BYTES) {
            at = call_site.rva;
        }
    }
    let mut count = -1i64;
    let mut range = [0u8; 16];
    if !objects.is_null() && Address::new(objects.value()).read_into(&mut range) {
        let begin = u64::from_le_bytes(range[..8].try_into().unwrap_or_default());
        let end = u64::from_le_bytes(range[8..].try_into().unwrap_or_default());
        if end >= begin {
            count = ((end - begin) / 8) as i64;
        }
    }
    let mut line = [0u8; LINE];
    let mut row = Row::begin(&mut line);
    row.append_text("[X4LAN] NATIVE_GATE EXIT_NOTE what=player_gone tick=").append_u64(c_api::stats_issued());
    row.append_text(" site=").append_hex(at);
    row.append_text(" objects=").append_i64(count);
    row.append_text(" skipped=").append_i64(skipped);
    row.append_text(" thread=").append_uint(os::thread_id());
    row.append_text("\r\n");
    if row.fits() {
        let length = row.len();
        c_api::note_write(&line[..length]);
    }
}
