//! The step watch's look at the asset loader during a hang (diagnostic, read only, on the watch thread with plain
//! reads of what other threads write): the change since the last look of the loader's queue depths, this module's
//! synchronous loads, the key being waited for and the asset manager's count per type (C: sorder_hang_base,
//! sorder_hang_text).
use core::ffi::c_int;

use x4::data::asset_manager::global::{INSTANCE, TYPE_COUNTS};
use x4::data::asset_manager::proposed::{QUEUE_RECORD_SIZE, QUEUE_STRIDE, QUEUES as QUEUE_FIRST};
use x4::data::asset_queue::proposed::DEPTH;
use x4::image::read_global;
use x4::{Address, Ordering, Row};

use super::c_api::image_loaded;
use super::state::STATE;
use super::types::{KEY_INDEX_MASK, QUEUES, SYNC, TYPES};

/// The asset manager's count per type now; None without an image or when unreadable.
fn type_counts() -> Option<[u32; TYPES]> {
    if !image_loaded() {
        return None;
    }
    read_global::<[u32; TYPES]>(&TYPE_COUNTS)
}

/// The base of the next hang text: the counts per type and the loads now (C's sorder_hang_base).
pub fn set_base() {
    let hang = &STATE.hang;
    hang.types.set(type_counts().unwrap_or([0; TYPES]));
    hang.loads.set(STATE.counts.loads.get());
    hang.us.set(STATE.counts.load_us.get());
}

/// The four queue depths in 'sync' while installed; None when not armed so or unreadable.
fn queue_depths() -> Option<[u64; QUEUES]> {
    if !STATE.installed.is_set() || STATE.mode.get() != SYNC || !image_loaded() {
        return None;
    }
    let manager = read_global::<usize>(&INSTANCE).map(Address::new).filter(|m| !m.is_null())?;
    let mut depth = [0u64; QUEUES];
    for (i, d) in depth.iter_mut().enumerate() {
        let record = (i * QUEUE_STRIDE as usize + QUEUE_FIRST) * QUEUE_RECORD_SIZE as usize;
        *d = manager.offset(record + DEPTH).read::<u64>()?;
    }
    Some(depth)
}

/// The hang text into `row`: its length, or 0 when it does not fit (C's sorder_hang_text; declared: the depths go
/// straight into the row where C cuts them at 48 bytes first, which only depths of over ten digits reach).
pub fn write_hang(row: &mut Row<'_>) -> c_int {
    let depths = queue_depths();
    let hang = &STATE.hang;
    let (loads, us) = (STATE.counts.loads.get(), STATE.counts.load_us.get());
    let key = hang.waiting.load(Ordering::SeqCst) as u64;
    row.key("queues");
    match depths {
        Some(d) => {
            row.append_u64(d[0]).append_text("/").append_u64(d[1]).append_text("/");
            row.append_u64(d[2]).append_text("/").append_u64(d[3]);
        }
        None => {
            row.append_text("-");
        }
    }
    row.key("sync_loads").append_text("+");
    row.append_u64(if loads >= hang.loads.get() { loads - hang.loads.get() } else { 0 });
    row.key("sync_load_ms").append_text("+");
    row.append_u64(if us >= hang.us.get() { (us - hang.us.get()) / 1000 } else { 0 });
    row.key("waiting");
    if key != 0 {
        row.append_uint(((key >> 32) & 0xff) as u32).append_text(":");
        row.append_hex_digits((key as u32) & KEY_INDEX_MASK, 6);
    } else {
        row.append_text("-");
    }
    row.key("assets");
    if !row.fits() {
        return 0;
    }
    if !write_type_changes(row) {
        return 0;
    }
    hang.loads.set(loads);
    hang.us.set(us);
    row.length()
}

/// The counts per type that changed since the base, "type:+delta" joined by ",", or "-"; the base moves on.
/// False when the row is full.
fn write_type_changes(row: &mut Row<'_>) -> bool {
    let mut changed = false;
    if let Some(now) = type_counts() {
        let base = STATE.hang.types.get();
        for t in 0..TYPES {
            if now[t] == base[t] {
                continue;
            }
            let delta = i64::from(now[t]) - i64::from(base[t]);
            if changed {
                row.append_text(",");
            }
            row.append_uint(t as u32).append_text(":");
            row.format_i64(c"%+lld", delta); // the sign always: no typed appender writes it
            if !row.fits() {
                return false;
            }
            changed = true;
        }
        STATE.hang.types.set(now);
    }
    if !changed {
        if !row.has_room(1) {
            return false;
        }
        row.append_text("-");
    }
    true
}
