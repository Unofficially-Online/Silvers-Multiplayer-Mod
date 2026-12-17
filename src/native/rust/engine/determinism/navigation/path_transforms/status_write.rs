//! The PATH_TRANSFORMS status row and the rows' text (C's ptf_status, ptf_row_text and their parts).
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::{
    INPUT_BYTES, MATRIX, Matrix, Mode, OUTCOME_NAMES, PortableRef, RING, RowCells, SITE_CALLS, SITES,
    row_kind,
};

/// Bytes of a reference's text and its NUL (C's `char out[40]`).
pub const REF_TEXT: usize = 40;

/// Lower-case hex digits.
const DIGITS: &[u8; 16] = b"0123456789abcdef";

/// `bytes` as lower-case hex, two digits a byte (C's row_hex_bytes); the text's length.
fn hex_text(bytes: &[u8], out: &mut [u8]) -> usize {
    for (i, byte) in bytes.iter().enumerate() {
        out[2 * i] = DIGITS[usize::from(byte >> 4)];
        out[2 * i + 1] = DIGITS[usize::from(byte & 15)];
    }
    2 * bytes.len()
}

/// A reference as text, "%016llx/%u/%u" (C's ptf_ref_text into `out` of REF_TEXT bytes); its length.
pub fn ref_text(r: PortableRef, out: &mut [u8; REF_TEXT]) -> usize {
    let mut text = Row::begin(out);
    text.append_hex64(r.key).append_text("/").append_uint(r.klass).append_text("/").append_uint(r.depth);
    text.len()
}

/// The bytes of a matrix as X4 keeps them (C's view of a float array as bytes).
fn matrix_bytes(matrix: &Matrix) -> [u8; INPUT_BYTES] {
    let mut bytes = [0u8; INPUT_BYTES];
    for (chunk, value) in bytes.chunks_exact_mut(4).zip(matrix.iter()) {
        chunk.copy_from_slice(&value.to_le_bytes());
    }
    bytes
}

/// `key=<ref>`.
fn ref_field(row: &mut Row<'_>, key: &str, r: PortableRef) {
    let mut text = [0u8; REF_TEXT];
    let n = ref_text(r, &mut text);
    row.chars(key, &text[..n]);
}

/// `key=<hex of bytes>`.
fn hex_field(row: &mut Row<'_>, key: &str, bytes: &[u8]) {
    let mut text = [0u8; 2 * INPUT_BYTES];
    let n = hex_text(bytes, &mut text);
    row.chars(key, &text[..n]);
}

/// A dock gate row: `native` holds the tuple, the model's dock_allowed, new, cheap, bank and the update counts
/// (C's ptf_dock_gate_row).
fn gate_row_text(row: &mut Row<'_>, index: u64, r: &RowCells, time: u64) {
    let input = matrix_bytes(&r.native.get());
    let word = |at: usize| u64::from_le_bytes(input[at..at + 8].try_into().expect("eight bytes"));
    let key = word(16);
    let klass = u32::from_le_bytes(input[24..28].try_into().expect("four bytes"));
    let dock_allowed = u32::from_le_bytes(input[32..36].try_into().expect("four bytes"));
    let (full, cheap) = (word(40), word(48));
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.text("site", "dock_gate");
    row.text("dock", "3");
    ref_field(row, "ship", r.ship.get());
    row.uint("new", u32::from(input[36]));
    row.uint("pending", u32::from(input[0]));
    row.uint("f5c", u32::from(input[1]));
    row.uint("ac8", u32::from(input[2]));
    row.hex_digits("m68", dock_allowed, 8);
    row.uint("list", u32::from(input[4]));
    row.uint("open", u32::from(input[5]));
    row.uint("dock_id", u32::from(input[28]));
    row.key("target");
    row.append_hex64(key);
    row.append_text("/");
    row.append_uint(klass);
    hex_field(row, "timer", &input[8..16]);
    row.uint("cheap_now", u32::from(input[37]));
    row.u64("full", full);
    row.u64("cheap", cheap);
    row.uint("bank", u32::from(input[38]));
    row.hex64("time", time);
}

/// A dock row's part: `native` holds the range test's inputs (C's ptf_dock_part).
fn dock_part(row: &mut Row<'_>, r: &RowCells) {
    let input = matrix_bytes(&r.native.get());
    let mut flags = [0u8; 12];
    for (i, at) in [44, 45, 46, 47, 56, 57].into_iter().enumerate() {
        hex_text(&input[at..at + 1], &mut flags[2 * i..2 * i + 2]);
    }
    row.text("outcome", OUTCOME_NAMES[(r.win.get().wrapping_sub(1) & 7) as usize]);
    row.text("dock", "1");
    ref_field(row, "ship", r.ship.get());
    hex_field(row, "slot", &input[..16]);
    hex_field(row, "local", &input[16..32]);
    hex_field(row, "range", &input[32..44]);
    hex_field(row, "timer", &input[48..56]);
    row.chars("flags", &flags);
}

/// A window row's part: `native` holds the return chain (C's ptf_window_part).
fn window_part(row: &mut Row<'_>, r: &RowCells) {
    let chain = r.native.get().map(f32::to_bits);
    row.text("outcome", OUTCOME_NAMES[(r.win.get().wrapping_sub(1) & 7) as usize]);
    row.key("chain");
    for (i, rva) in chain.iter().take(8).enumerate() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_hex(*rva);
    }
}

/// What the ring holds at an index.
pub enum Slot {
    /// Overwritten by later rows.
    Evicted,
    /// Being written (or written under another index).
    Busy,
    /// Complete, at this place of the ring.
    Ready(x4::OwnCells<RowCells, RING>, usize),
}

/// The ring's row of an index (C's ptf_row_text before its status_begin): None when there is no ring or no such
/// row yet, which leaves the caller's buffer untouched.
pub fn row_find(index: u64) -> Option<Slot> {
    let count = STATE.counts.rows.load(Ordering::SeqCst);
    let ring = STATE.ring.get()?;
    if index as i64 >= count {
        return None;
    }
    if count > RING as i64 && index < (count - RING as i64) as u64 {
        return Some(Slot::Evicted);
    }
    let at = (index % RING as u64) as usize;
    if ring.rows()[at].ready.load(Ordering::SeqCst) != index as i64 + 1 {
        return Some(Slot::Busy);
    }
    Some(Slot::Ready(ring, at))
}

/// The PATH_TRANSFORMS row of one index (C's ptf_row_text after its status_begin): 0 when it is being written;
/// an evicted row says evicted=1.
pub fn row_text_write(index: u64, slot: Slot, row: &mut Row<'_>) -> i32 {
    let (ring, at) = match slot {
        Slot::Evicted => {
            row.u64("index", index);
            row.text("evicted", "1");
            return row.end();
        }
        Slot::Busy => return 0,
        Slot::Ready(ring, at) => (ring, at),
    };
    let r = &ring.rows()[at];
    let time = r.time.get().to_bits();
    if r.dock.get() == row_kind::DOCK_GATE {
        gate_row_text(row, index, r, time);
        return row.end();
    }
    let dock = r.dock.get();
    let show_native = r.mode.get() == Mode::OBSERVE.value() as u32 && dock != row_kind::DOCK;
    let site = r.site.get() as usize;
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.text("site", SITE_CALLS[if site < SITES { site } else { 0 }].name);
    row.text("mode", if r.mode.get() == Mode::OBSERVE.value() as u32 { "observe" } else { "sim" });
    ref_field(row, "a", r.a.get());
    ref_field(row, "b", r.b.get());
    if r.object.get() != 0 {
        ref_field(row, "object", r.obj.get());
    } else {
        row.text("object", "-");
    }
    row.hex_digits("ctrl", r.ctrl_vt.get(), 8);
    row.hex64("time", time);
    row.uint("differs", r.differs.get());
    row.key("sim");
    let mut text = [0u8; 2 * INPUT_BYTES];
    let n = hex_text(&matrix_bytes(&r.sim.get()), &mut text);
    row.append_chars(&text[..n]);
    if show_native {
        row.append_text(" native=");
        let n = hex_text(&matrix_bytes(&r.native.get()), &mut text);
        row.append_chars(&text[..n]);
    }
    if row.fits() && dock == row_kind::WITH_SHIP {
        ref_field(row, "ship", r.ship.get());
    }
    if row.fits() && dock == row_kind::DOCK {
        dock_part(row, r);
    } else if row.fits() && r.win.get() != 0 {
        window_part(row, r);
    }
    row.end()
}

/// The PATH_TRANSFORMS status row (C's ptf_status): its length, 0 when it does not fit.
pub fn status_write(row: &mut Row<'_>) -> i32 {
    let counts = &STATE.counts;
    let time = STATE.last_time.get().to_bits();
    let mode = STATE.mode.get();
    row.text(
        "mode",
        if mode == Mode::SIM {
            "sim"
        } else if mode == Mode::OBSERVE {
            "observe"
        } else if mode == Mode::ALL {
            "all"
        } else if mode == Mode::ALL_OUTSIDE {
            "all+outside"
        } else {
            "off"
        },
    );
    row.int("installed", STATE.installed.raw());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.i64("outside", counts.outside.load(Ordering::SeqCst));
    // 'all+outside': calls outside a pass that went on to the composition (no view / with a view).
    let (composed, composed_view) = super::transforms_compose::outside_composed();
    row.i64("outside_composed", composed);
    row.i64("outside_composed_view", composed_view);
    row.i64("trivial", counts.trivial.load(Ordering::SeqCst));
    row.i64("spaces", counts.spaces.load(Ordering::SeqCst));
    row.i64("diverted", counts.diverted.load(Ordering::SeqCst));
    row.i64("objects", counts.objects.load(Ordering::SeqCst));
    row.i64("nav", counts.nav.load(Ordering::SeqCst));
    row.i64("not_ancestor", counts.not_ancestor.load(Ordering::SeqCst));
    row.i64("differs", counts.differs.load(Ordering::SeqCst));
    row.i64("rows", counts.rows.load(Ordering::SeqCst));
    row.i64("dropped", counts.dropped.load(Ordering::SeqCst));
    row.i64("failures", counts.failures.load(Ordering::SeqCst));
    row.i64("dock_agents", counts.dock_agents.load(Ordering::SeqCst));
    row.i64("siblings", counts.siblings.load(Ordering::SeqCst));
    row.key("parents");
    row.append_i64(counts.parent_calls.load(Ordering::SeqCst));
    row.append_text("/");
    row.append_i64(counts.parent_differs.load(Ordering::SeqCst));
    row.hex64("time", time);
    row.key("sites");
    if !row.fits() {
        return 0;
    }
    for (i, site) in SITE_CALLS.iter().enumerate() {
        row.append_text(if i != 0 { "," } else { "" });
        row.append_text(site.name);
        row.append_text(":");
        row.append_i64(counts.site_calls[i].load(Ordering::SeqCst));
        if !row.fits() {
            return 0;
        }
    }
    row.length()
}

/// A matrix's float count (keeps the row layout's assumption visible).
const _: () = assert!(MATRIX * 4 == INPUT_BYTES);
