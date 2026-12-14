//! The ring of SPEECH_* rows (requests, starts, cuts, ends, duration changes: a few a minute) and their text for
//! the probe's log; gate.speech_local_rows() hands the new ones out.
use x4::data::{entity_speak_data as speak, speak_line};
use x4::{Address, Row};

use super::c_api;
use super::state::STATE;
use super::types::{CHAIN, CUE_BYTES, ROW_CUT, ROW_END, ROW_REQUEST, ROW_ROOM, ROWS, RowEntry};

/// The row at ring position `at`.
pub fn entry(at: u32) -> &'static RowEntry {
    &STATE.rows.ring[at as usize % ROWS]
}

/// The speak data's state, -1 for none or unreadable (C: spl_data_state).
pub fn data_state(data: Address) -> i32 {
    if data.is_null() {
        return -1;
    }
    data.offset(speak::STATE).read::<i32>().unwrap_or(-1)
}

/// The speaking entity's runtime ID, 0 for none or unreadable (C: spl_data_speaker).
pub fn data_speaker(data: Address) -> u64 {
    if data.is_null() {
        return 0;
    }
    data.offset(speak::ENTITY_ID).read::<u64>().unwrap_or(0)
}

/// A request's row after X4's own request: the speak data's state then and the request's answer
/// (C: spl_row_answer).
pub fn row_answer(at: u32, data: Address, result: u8) {
    let row = entry(at);
    let mut state = row.state.get();
    state[1] = data_state(data);
    row.state.set(state);
    row.result.set(i32::from(result));
}

/// A new row of `kind` for `data` (and a request's `lines`), cleared and filled with what every kind shows; its
/// ring position (C: spl_row).
pub fn row(kind: u32, data: Address, lines: Address, owner: u32, muted: i32) -> u32 {
    let id = data_speaker(data);
    let written = STATE.rows.written.get();
    STATE.rows.written.set(written.wrapping_add(1));
    let at = written % ROWS as u32;
    let row = entry(at);
    row.clear();
    row.tick.set(x4::gate::tick());
    row.speaker.set(id);
    row.kind.set(kind);
    row.owner.set(owner);
    row.scope.set(c_api::scope_slot());
    row.muted.set(if muted < 0 { 2 } else { muted as u32 });
    let state = data_state(data);
    row.state.set([state, state]);
    row.result.set(-1);
    if !lines.is_null()
        && let Some([begin, end]) = lines.read::<[usize; 2]>()
        && end > begin
    {
        row.count.set(((end - begin) / speak_line::SIZE as usize) as u32);
        row.line.set(Address::new(begin).read::<[u32; 2]>().unwrap_or([0, 0]));
    }
    if kind == ROW_REQUEST
        && let Some(name) = c_api::cue_name()
    {
        // snprintf(cue, 56, "%s", name): the name cut to 55 bytes and its NUL
        let mut cue = [0u8; CUE_BYTES];
        let take = name.len().min(CUE_BYTES - 1);
        cue[..take].copy_from_slice(&name[..take]);
        row.cue.set(cue);
    }
    at
}

/// A SPEECH_CUT line's fields (C: spl_cut_text).
fn cut_text(out: &mut Row, row: &RowEntry) {
    out.word("SPEECH_CUT");
    out.u64("tick", row.tick.get());
    out.hex_u64("speaker", row.speaker.get());
    out.uint("owner", row.owner.get());
    out.uint("scope", row.scope.get());
    out.hex_u64("first", row.first.get());
    out.hex_u64("ended", row.chosen.get());
    out.uint("candidates", row.all.get());
    out.key("own");
    out.append_uint(row.same.get());
}

/// A SPEECH_END line's fields (the line end's row), or SPEECH_DUR's (a duration changed after the start)
/// (C: spl_end_text).
fn end_text(out: &mut Row, row: &RowEntry) {
    if row.kind.get() == ROW_END {
        out.word("SPEECH_END");
        out.u64("tick", row.tick.get());
        out.hex_u64("speaker", row.speaker.get());
        out.uint("owner", row.owner.get());
        out.uint("scope", row.scope.get());
        out.hex_u64("caller", row.first.get());
        out.int("interrupted", row.result.get());
        out.int("state", row.state.get()[0]);
        out.key("line");
        out.append_uint(row.line.get()[0]);
        out.append_text("/");
        out.append_uint(row.count.get());
        out.hex64("clock", row.chosen.get());
        out.hex64("start", row.start.get());
        out.key("duration");
        out.append_hex64(row.duration.get());
    } else {
        out.word("SPEECH_DUR");
        out.u64("tick", row.tick.get());
        out.hex_u64("speaker", row.speaker.get());
        out.uint("owner", row.owner.get());
        out.uint("scope", row.scope.get());
        out.int("state", row.state.get()[0]);
        out.hex("handle", row.all.get());
        out.int("ui", row.result.get());
        out.hex64("old", row.first.get());
        out.hex64("new", row.chosen.get());
        out.hex64("start", row.start.get());
        out.key("clock");
        out.append_hex64(row.duration.get());
    }
}

/// A SPEECH_REQUEST or a SPEECH_START line's fields (C: spl_speech_text).
fn speech_text(out: &mut Row, row: &RowEntry) {
    if row.kind.get() == ROW_REQUEST {
        let line = row.line.get();
        let state = row.state.get();
        out.word("SPEECH_REQUEST");
        out.u64("tick", row.tick.get());
        out.hex_u64("speaker", row.speaker.get());
        out.key("line");
        out.append_uint(line[0]);
        out.append_text(":");
        out.append_uint(line[1]);
        out.uint("count", row.count.get());
        out.uint("owner", row.owner.get());
        out.uint("scope", row.scope.get());
        out.key("state");
        out.append_int(state[0]);
        out.append_text("/");
        out.append_int(state[1]);
        out.int("result", row.result.get());
        out.key("cue");
        let cue = row.cue.get();
        let length = cue.iter().position(|&b| b == 0).unwrap_or(CUE_BYTES);
        if length != 0 {
            out.append_chars(&cue[..length]);
        } else {
            out.append_text("-");
        }
    } else {
        let state = row.state.get();
        out.word("SPEECH_START");
        out.u64("tick", row.tick.get());
        out.hex_u64("speaker", row.speaker.get());
        out.uint("owner", row.owner.get());
        out.uint("scope", row.scope.get());
        out.uint("muted", row.muted.get());
        out.int("state", state[0]);
        out.int("after", state[1]);
        out.hex64("start", row.start.get());
        out.hex64("duration", row.duration.get());
        out.u64("offset", row.offset.get());
        out.uint("variant", row.variant.get());
        out.key("handle");
        out.append_hex(row.all.get());
    }
}

/// The rows not handed out yet, one per line, into `out`; the oldest are lost when more than the ring came between
/// two reads; the length (C: spl_rows_text).
pub fn rows_text(out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let mut n: usize = 0;
    if let Some(first) = out.first_mut() {
        *first = 0;
    }
    let rows = &STATE.rows;
    if rows.written.get().wrapping_sub(rows.read.get()) > ROWS as u32 {
        rows.read.set(rows.written.get().wrapping_sub(ROWS as u32));
    }
    while rows.read.get() != rows.written.get() && n + ROW_ROOM < capacity {
        let at = rows.read.get();
        rows.read.set(at.wrapping_add(1));
        let row = entry(at);
        let mut text = Row::begin(&mut out[n..]);
        if row.kind.get() >= ROW_END {
            end_text(&mut text, row);
            if !text.has_room(1) {
                break; // the line with its newline
            }
            let chain = row.chain.get();
            for (i, link) in chain.iter().enumerate().take(CHAIN) {
                // the chain on the same line, each link whole or not
                let mark = text.mark();
                if i != 0 {
                    text.append_text("/");
                } else {
                    text.key("chain");
                }
                text.append_hex(*link);
                text.keep_whole(mark, 0);
            }
            if text.has_room(1) {
                text.append_text("\n");
            }
            n = n.wrapping_add(text.length() as usize);
            continue;
        }
        if row.kind.get() == ROW_CUT {
            cut_text(&mut text, row);
        } else {
            speech_text(&mut text, row);
        }
        text.append_text("\n");
        if !text.fits() {
            break;
        }
        n = n.wrapping_add(text.length() as usize);
    }
    n as i32
}
