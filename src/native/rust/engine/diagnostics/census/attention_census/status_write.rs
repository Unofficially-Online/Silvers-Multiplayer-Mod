//! The status row of gate.attention_census_run and the level text both kinds of row share.
use core::ffi::c_int;
use core::fmt::Write;

use x4::Row;

use super::state::{LEVELS, STATE};

/// "a/b/c..." of the levels: at most LEVELS numbers of 10 digits and their slashes.
pub struct LevelText {
    /// The text and its terminating 0.
    bytes: [u8; LEVELS * 11 + 1],
    /// Bytes written.
    used: usize,
}

impl Write for LevelText {
    /// Appends text while it leaves room for the terminating 0, as snprintf's count test does.
    fn write_str(&mut self, s: &str) -> core::fmt::Result {
        let end = self.used + s.len();
        // C: snprintf's count must stay below the capacity (the terminating 0 needs a place).
        if end >= self.bytes.len() {
            return Err(core::fmt::Error);
        }
        self.bytes[self.used..end].copy_from_slice(s.as_bytes());
        self.used = end;
        Ok(())
    }
}

impl LevelText {
    /// The text written.
    pub fn text(&self) -> &[u8] {
        &self.bytes[..self.used]
    }
}

/// The levels as "a/b/c..."; None when the text does not fit (never with 12 levels).
pub fn level_text(levels: &[u32]) -> Option<LevelText> {
    let mut text = LevelText { bytes: [0; LEVELS * 11 + 1], used: 0 };
    for (i, level) in levels.iter().enumerate() {
        let separator = if i != 0 { "/" } else { "" };
        write!(text, "{separator}{level}").ok()?;
    }
    Some(text)
}

/// ATTENTION_CENSUS: armed= every= at= runs= total= levels= classes= sectors= pairs= faults= full= us=.
/// Answers the row's length, 0 when the levels do not fit or the row is cut.
pub fn status(row: &mut Row<'_>) -> c_int {
    let Some(levels) = level_text(&STATE.levels.load()) else { return 0 };
    row.int("armed", i32::from(STATE.every.get() != 0));
    row.uint("every", STATE.every.get());
    row.u64("at", if STATE.tick.get() == u64::MAX { 0 } else { STATE.tick.get() });
    row.u64("runs", STATE.runs.get());
    row.u64("total", STATE.total.get());
    row.chars("levels", levels.text());
    row.uint("classes", STATE.class_count.get());
    row.uint("sectors", STATE.sector_count.get());
    row.uint("pairs", STATE.pair_count.get());
    row.u64("faults", STATE.faults.get());
    row.key("full");
    row.append_u64(STATE.full.at(0));
    row.append_text("/");
    row.append_u64(STATE.full.at(1));
    row.append_text("/");
    row.append_u64(STATE.full.at(2));
    row.u64("us", STATE.micros.get());
    row.end()
}
