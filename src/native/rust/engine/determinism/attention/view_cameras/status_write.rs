//! The VIEW_CAMERAS status row (C's vcam_status): ids= the shown anchors' IDs; animated= on/notes; at= first
//! latches anchored at the camera/at the target.
use core::fmt::Write;

use x4::Row;
use x4::c::c_int;

use super::state::STATE;
use super::types::MAX;

/// Bytes of C's ids buffer (VCAM_MAX * 18 + 2).
const IDS_BYTES: usize = MAX * 18 + 2;

/// The row; its length (C's status_end).
pub fn status_write(row: &mut Row<'_>) -> c_int {
    let noted = (0..MAX).filter(|&i| STATE.shots.at(i).used != 0).count() as u32;
    let mut ids = IdsText { bytes: [0; IDS_BYTES], used: 0 };
    ids_write(&mut ids);
    row.int("armed", STATE.armed.get());
    row.uint("shown", STATE.shown.get());
    row.chars("ids", ids.text());
    row.uint("noted", noted);
    row.u64("adds", STATE.adds.get());
    row.u64("ends", STATE.ends.get());
    row.u64("dropped", STATE.dropped.get());
    row.u64("gone", STATE.gone.get());
    row.u64("local", STATE.local.get());
    row.u64("other", STATE.other.get());
    row.u64("no_shot", STATE.no_shot.get());
    row.u64("full", STATE.full.get());
    row.u64("chains", STATE.chains.get());
    row.u64("peak", STATE.peak.get());
    row.key("animated");
    row.append_int(STATE.animated.get());
    row.append_text("/");
    row.append_u64(STATE.animated_notes.get());
    row.ctext("why", STATE.why.get());
    row.key("at");
    row.append_u64(STATE.at_camera.get());
    row.append_text("/");
    row.append_u64(STATE.at_target.get());
    row.end()
}

/// C's ids text: "-" when none is shown, else the shown IDs in hex, comma-separated (C's "%s%llx" snprintf
/// loop, written before the row: the status dump's widest mode does not reach it, as in C).
fn ids_write(ids: &mut IdsText) {
    let shown = STATE.shown.get() as usize;
    if shown == 0 {
        ids.used = 1;
        ids.bytes[0] = b'-';
        return;
    }
    for i in 0..shown {
        let _ = write!(ids, "{}{:x}", if i != 0 { "," } else { "" }, STATE.shown_ids.at(i));
    }
}

/// C's char ids[] buffer: bytes kept, at most IDS_BYTES - 1 (snprintf's room for its NUL).
struct IdsText {
    /// The buffer.
    bytes: [u8; IDS_BYTES],
    /// Bytes written.
    used: usize,
}

impl IdsText {
    /// The text written so far.
    fn text(&self) -> &[u8] {
        &self.bytes[..self.used]
    }
}

impl Write for IdsText {
    /// Append as far as the buffer holds (C's snprintf truncation; unreachable: 8 IDs need 135 bytes at most).
    fn write_str(&mut self, s: &str) -> core::fmt::Result {
        let room = IDS_BYTES - 1 - self.used;
        let n = s.len().min(room);
        self.bytes[self.used..self.used + n].copy_from_slice(&s.as_bytes()[..n]);
        self.used += n;
        Ok(())
    }
}
