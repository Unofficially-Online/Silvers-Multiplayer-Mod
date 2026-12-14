//! Decode one entry at a time. Counts make a row visible only after its payload has been accepted.
use super::Checked;
use super::c_api::{self, Value};
use super::state::STATE;
use super::types::{
    CONSUMED_CAP, HIT_BYTES, HIT_HEADER, HIT_RING_SIZE, HIT_ROW, SEATED, SECTION_MAX, SLOTS, STAGED_MAX,
    UI_RING_SIZE, UiEntry,
};

/// Invalidate the previous package without clearing the unpublished hit payloads or the ship mask.
pub fn reset() {
    c_api::received().fill(0);
    STATE.held.fill(0);
    STATE.held_seen.set(false);
    STATE.seen.set(false);
    for row in &STATE.ui {
        for entry in row {
            entry.set(UiEntry::ZERO);
        }
    }
    STATE.tick.fill(0);
    STATE.count.fill(0);
    STATE.consumed_count.set(0);
}

/// Slot one's carried state defaults to seated before a successful m5 entry.
pub fn foot_state() -> u32 {
    if STATE.seen.get() { c_api::rx_foot.get() } else { SEATED }
}

/// The consumed projectile keys occupy sixteen hex digits apiece.
fn keys_get(value: &Value) -> Checked {
    let count = value.chars / 16;
    if STATE.consumed_count.get() != 0
        || value.chars == 0
        || !value.chars.is_multiple_of(16)
        || count > CONSUMED_CAP
        || !value.decode(&mut STATE.consumed.bytes_mut()[..count * 8])
    {
        return Err(c"state_hit");
    }
    STATE.consumed_count.set(count as u32);
    Ok(())
}

/// A UI entry must be unique and present. Its apply tick is checked once T is known.
fn ui_get(name: &[u8], value: &Value) -> Checked {
    let (k, i) = c_api::ui_indices(name).ok_or(c"state_ui")?;
    if k >= SLOTS || i >= UI_RING_SIZE || STATE.ui[k][i].get().present != 0 {
        return Err(c"state_ui");
    }
    if !value.decode(c_api::ui_bytes(k, i)) {
        return Err(c"state_ui");
    }
    let entry = STATE.ui[k][i].get();
    if entry.present == 0 || entry.length as usize > SECTION_MAX {
        return Err(c"state_ui");
    }
    Ok(())
}

/// Decode one hit row. C stores the tick before validating the count and ring position.
fn hits_get(name: &[u8], value: &Value) -> Checked {
    let i = c_api::hit_index(name).ok_or(c"state_hit")?;
    let bytes = value.chars / 2;
    if i >= HIT_RING_SIZE
        || STATE.count.at(i) != 0
        || !value.chars.is_multiple_of(2)
        || !(HIT_HEADER..=HIT_HEADER + HIT_ROW).contains(&bytes)
    {
        return Err(c"state_hit");
    }
    let hit = &mut STATE.incoming.bytes_mut()[..bytes];
    if !value.decode(hit) {
        return Err(c"state_hit");
    }
    let tick = u64::from_le_bytes(hit[..8].try_into().expect("hit tick"));
    STATE.tick.set_at(i, tick);
    let count = u32::from_le_bytes(hit[8..12].try_into().expect("hit count"));
    if count == 0
        || count as usize > STAGED_MAX
        || bytes != HIT_HEADER + count as usize * HIT_BYTES
        || tick % HIT_RING_SIZE as u64 != i as u64
    {
        return Err(c"state_hit");
    }
    STATE.hits[i].bytes_mut()[..bytes - HIT_HEADER].copy_from_slice(&hit[HIT_HEADER..]);
    STATE.count.set_at(i, count);
    Ok(())
}

/// None leaves an unrecognised name for pilot_join. Each recognised entry consumes the entire value.
pub fn get(name: &[u8], value: &Value) -> Option<Checked> {
    Some(match name {
        b"m5" => {
            if STATE.seen.get() || !value.decode(c_api::received()) {
                return Some(Err(c"state_m5"));
            }
            STATE.seen.set(true);
            Ok(())
        }
        b"dh" => {
            if STATE.held_seen.get() || !value.decode(STATE.held.bytes_mut()) {
                return Some(Err(c"state_m5"));
            }
            STATE.held_seen.set(true);
            Ok(())
        }
        b"hc" => keys_get(value),
        [b'u', b'r', _, ..] => ui_get(name, value),
        [b'h', b'r', _, ..] => hits_get(name, value),
        _ => return None,
    })
}

/// Require both fixed records and only entries for apply ticks after the save.
pub fn complete(t: u64) -> Checked {
    if !STATE.seen.get() || !STATE.held_seen.get() {
        return Err(c"state_missing");
    }
    for row in &STATE.ui {
        for (i, cell) in row.iter().enumerate() {
            let entry = cell.get();
            if entry.present != 0 && (entry.tick <= t || entry.tick % UI_RING_SIZE as u64 != i as u64) {
                return Err(c"state_ui");
            }
        }
    }
    for i in 0..HIT_RING_SIZE {
        if STATE.count.at(i) != 0 && STATE.tick.at(i) <= t {
            return Err(c"state_hit");
        }
    }
    Ok(())
}
