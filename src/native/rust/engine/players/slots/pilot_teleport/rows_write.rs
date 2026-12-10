//! The PILOT_TELEPORT rows of the probe: one per event for a player of the session, a ring the probe's frame takes.
use x4::{Address, Ordering, Row, data};

use super::c_api;
use super::state::STATE;
use super::types::ROWS;

/// What happened to one event, as its row names it.
#[derive(Clone, Copy)]
pub struct Event {
    /// The slot (1 for X4's own player).
    pub slot: u32,
    /// The event's room.
    pub room: Address,
    /// The room the player was in (its parent before the event).
    pub old: Address,
    /// X4's place (three position floats first), NULL none.
    pub place: Address,
    /// The event's control flag.
    pub control: u8,
    /// The event's posted flag.
    pub posted: u8,
    /// The event's bare flag.
    pub bare: u8,
}

/// One row for the probe: the room's and the old room's IDs, the place, the flags and `what` (its pieces in
/// order); a full ring drops and counts (ptele_row).
pub fn write_row(event: &Event, what: &[&str]) {
    let mut to = 0u64;
    let mut from = 0u64;
    let mut at = [0f32; 3];
    if !event.room.is_null()
        && let Some(id) = event.room.offset(data::component::RUNTIME_ID.offset).read::<u64>()
    {
        to = id;
    }
    if !event.old.is_null() {
        from = c_api::up_id(event.old, data::class_id::proposed::ROOM as i32);
    }
    if !event.place.is_null() {
        let _ = event.place.read_slice(&mut at);
    }
    let count = STATE.rows.count.get();
    if count as usize >= ROWS {
        STATE.counts.rows_dropped.fetch_add(1, Ordering::SeqCst);
        return;
    }
    STATE.rows.count.set(count + 1);
    STATE.rows.ring[count as usize].with_mut(|out| {
        let mut row = Row::begin(out);
        row.append_text("slot=").append_uint(event.slot).append_text(" tick=").append_u64(c_api::issued());
        row.append_text(" room=").append_hex_u64(to).append_text(" from=").append_hex_u64(from);
        row.append_text(" at=").append_fixed(f64::from(at[0]), 3).append_text(",");
        row.append_fixed(f64::from(at[1]), 3).append_text(",").append_fixed(f64::from(at[2]), 3);
        row.append_text(" flags=").append_uint(u32::from(event.control)).append_text("/");
        row.append_uint(u32::from(event.posted)).append_text("/").append_uint(u32::from(event.bare));
        row.append_text(" ");
        for piece in what {
            row.append_text(piece);
        }
    });
}

/// The rows since the last take into the taken text, " | " between them, then "dropped=<n>" when rows were
/// dropped; the ring and the dropped count emptied. False (nothing written) when there was nothing (ptele_take_rows).
pub fn take_rows() -> bool {
    let count = STATE.rows.count.get();
    if count == 0 && STATE.counts.rows_dropped.load(Ordering::SeqCst) == 0 {
        return false;
    }
    STATE.rows.taken.with_mut(|out| {
        out[0] = 0;
        let mut row = Row::begin(out);
        for i in 0..count as usize {
            if i != 0 {
                row.append_text(" | ");
            }
            STATE.rows.ring[i].with_mut(|text| {
                let end = text.iter().position(|&b| b == 0).unwrap_or(text.len());
                row.append_chars(&text[..end]);
            });
        }
        let dropped = STATE.counts.rows_dropped.load(Ordering::SeqCst);
        if dropped != 0 && row.fits() {
            if !row.is_empty() {
                row.append_text(" | ");
            }
            row.append_text("dropped=").append_i64(dropped);
        }
    });
    STATE.rows.count.set(0);
    STATE.counts.rows_dropped.store(0, Ordering::SeqCst);
    true
}

/// The taken text's bytes before its NUL, for `body` (the Lua method pushes them).
pub fn with_taken<R>(body: impl FnOnce(&[u8]) -> R) -> R {
    STATE.rows.taken.with_mut(|out| {
        let end = out.iter().position(|&b| b == 0).unwrap_or(out.len());
        body(&out[..end])
    })
}
