//! The places this client's map asked for, as the text the input wire sends: 'ref,ref,...'.
use core::fmt::Write;

use super::c_api;
use super::state::STATE;
use super::types::HISTORY_TICKS;

/// One snprintf piece: its bytes, at most 11 (a comma and ten hex digits).
struct Piece {
    /// The text.
    bytes: [u8; 16],
    /// Its length.
    used: usize,
}

impl Write for Piece {
    /// Appends text (a piece never grows past its 16 bytes).
    fn write_str(&mut self, text: &str) -> core::fmt::Result {
        let end = self.used + text.len();
        self.bytes.get_mut(self.used..end).ok_or(core::fmt::Error)?.copy_from_slice(text.as_bytes());
        self.used = end;
        Ok(())
    }
}

/// C's snprintf(out + at, room, "%s%010llx", at ? "," : "", runtime): writes what fits and a 0, answers the
/// full length.
fn piece_write(out: &mut [u8], at: usize, runtime: u64) -> usize {
    let mut piece = Piece { bytes: [0; 16], used: 0 };
    let separator = if at != 0 { "," } else { "" };
    // A piece always fits its 16 bytes (at most 11 characters).
    let _ = write!(piece, "{separator}{runtime:010x}");
    let room = out.len() - at;
    let copied = piece.used.min(room - 1);
    out[at..at + copied].copy_from_slice(&piece.bytes[..copied]);
    out[at + copied] = 0;
    piece.used
}

/// The runtime IDs this client's map asked for in the last HISTORY_TICKS ticks, with a portable key, into `out`;
/// false only for an empty buffer (mfresh_wants).
pub fn wants(out: &mut [u8]) -> bool {
    let mut at = 0;
    if out.is_empty() {
        return false;
    }
    out[0] = 0;
    for i in 0..c_api::MAP_WANTS {
        let runtime = c_api::want_runtime(i);
        if runtime == 0 || c_api::issued() > c_api::want_tick(i).wrapping_add(HISTORY_TICKS) {
            continue;
        }
        if runtime >> 40 != 0 {
            continue;
        }
        let key = match STATE.key_test.get() {
            Some(key_test) => key_test(runtime),
            None => c_api::world_identity_portable(runtime),
        };
        if key == 0 {
            continue;
        }
        let n = piece_write(out, at, runtime);
        if n >= out.len() - at {
            out[at] = 0;
            break;
        }
        at += n;
    }
    true
}
