//! The NAV_SEARCH rows: one per watched search, kept in a growing buffer under its lock and handed to the sink
//! at every gate tick.
use x4::c::c_char;
use x4::crt::CBlock;
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::{CAP, FIRST_CAPACITY};

/// What one row says (C's navs_row arguments after the buffer).
pub struct RowFields {
    /// The gate's tick.
    pub tick: u64,
    /// The caller: RVA of X4's return address (0 unknown).
    pub caller: u32,
    /// The thread: 'f' the frame's, 'm' main, 'o' other.
    pub thread: u8,
    /// The search's limit in seconds.
    pub limit: f64,
    /// Nodes over the call's loop runs.
    pub steps: u64,
    /// The call's loop runs.
    pub runs: u32,
    /// How the last run stopped (0 by itself, 'b', 't').
    pub stop: u8,
    /// At which step count it stopped.
    pub stop_steps: u64,
    /// The search's result (-1: no path).
    pub result: f32,
    /// The call's microseconds (-1 unknown).
    pub us: i64,
}

/// Write a NAV_SEARCH row: the tick, the caller, the thread, the limit, the steps and runs, how the last run
/// stopped and at which step count, the result, the microseconds; then CRLF.
pub fn row_write(row: &mut Row<'_>, fields: &RowFields) {
    row.word("[X4LAN]");
    row.word("NATIVE_GATE");
    row.word("NAV_SEARCH");
    row.u64("tick", fields.tick);
    row.hex("caller", fields.caller);
    row.char("thread", fields.thread);
    row.general("limit", fields.limit, 6);
    row.u64("steps", fields.steps);
    row.uint("runs", fields.runs);
    row.char("stop", if fields.stop != 0 { fields.stop } else { b'-' });
    row.u64("at", fields.stop_steps);
    row.int("found", i32::from(fields.result >= 0.0));
    row.general("result", f64::from(fields.result), 9);
    row.key("us");
    row.append_i64(fields.us);
    row.append_text("\r\n");
}

/// Copy `row` into the buffer, growing it (doubling from 1 MiB, at most CAP); a row without room is dropped.
pub fn append(row: &[u8]) {
    STATE.lock.with_exclusive(|| {
        let used = STATE.used.get();
        let capacity = STATE.capacity.get();
        if used + row.len() > capacity && capacity < CAP {
            let mut want = if capacity != 0 { capacity * 2 } else { FIRST_CAPACITY };
            while want < used + row.len() {
                want *= 2;
            }
            let grown = match STATE.buffer.get() {
                Some(block) => block.resize(want),
                None => CBlock::<c_char>::allocate(want),
            };
            if let Some(block) = grown {
                STATE.buffer.set(Some(block));
                STATE.capacity.set(want);
            }
        }
        let capacity = STATE.capacity.get();
        match STATE.buffer.get() {
            Some(block) if used + row.len() <= capacity => {
                block.with_mut(|room| {
                    for (to, &from) in room[used..used + row.len()].iter_mut().zip(row) {
                        *to = from as c_char;
                    }
                });
                STATE.used.set(used + row.len());
                STATE.rows.fetch_add(1, Ordering::SeqCst);
            }
            _ => {
                STATE.dropped.fetch_add(1, Ordering::SeqCst);
            }
        }
    });
}

/// Hand the buffered rows to the sink (none set: nothing happens).
pub fn flush() {
    let Some(sink) = STATE.sink.get() else {
        return;
    };
    STATE.lock.with_exclusive(|| {
        let used = STATE.used.get();
        if used != 0 {
            if let Some(block) = STATE.buffer.get() {
                sink(block.as_ptr(), used as i32);
            }
            STATE.used.set(0);
        }
    });
}
