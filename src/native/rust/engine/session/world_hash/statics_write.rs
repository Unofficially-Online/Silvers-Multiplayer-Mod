//! WORLD_STATIC rows (diagnostic): at the listed ticks' captures one row per positional object whose motion the
//! census does not hash, every space a destination is composed through, and every controllable (C: static.h).
use x4::crt::CBlock;
use x4::data::{cluster, component, highway, navigation_controller, pathing_state, positional, sector, zone};
use x4::{Address, Row, image};

use super::c_api::reader;
use super::state::STATE;
use super::types::{Item, STATIC_TICKS};

/// Bytes of one pose in the row: a pose is 0x40 bytes of text pairs.
const POSE_BYTES: usize = 0x40;
/// Bytes one bank's text takes at most: ` bankN=` and the first bytes of the bank as hex pairs.
const BANK_BYTES: usize = navigation_controller::proposed::PATHING_POSE_SIZE as usize;
/// Bytes of the banks' text at most: ` sel=N` and both banks.
const BANKS_TEXT: usize = 16 + 2 * (8 + BANK_BYTES * 2);
/// Free bytes the text buffer needs before a row is written.
const ROW_ROOM: usize = 1024;
/// The buffer's first size: 4 MiB.
const FIRST_CAPACITY: usize = 1 << 22;
/// The selector a failed read leaves.
const SELECTOR_UNREAD: u32 = 9;
/// Lowercase hex digits.
const DIGITS: &[u8; 16] = b"0123456789abcdef";

/// List a WORLD_STATIC tick; false for 0 or a full list, true again for one already listed.
pub fn tick_add(tick: u64) -> bool {
    let statics = &STATE.statics;
    let listed = statics.tick_count.get() as usize;
    if tick == 0 || listed >= STATIC_TICKS {
        return false;
    }
    if (0..listed).any(|i| statics.ticks.at(i) == tick) {
        return true;
    }
    statics.ticks.set_at(listed, tick);
    statics.tick_count.set(listed as u32 + 1);
    true
}

/// A new capture's WORLD_STATIC state: off, empty, at `tick`; the capture's own tick turns the rows on.
pub fn reset(tick: u64) {
    let statics = &STATE.statics;
    statics.now.set(0);
    statics.used.set(0);
    statics.tick.set(tick);
    for i in 0..statics.tick_count.get() as usize {
        if statics.ticks.at(i) == tick {
            statics.now.set(1);
        }
    }
}

/// Whether `kind` is a space a destination is composed through: a zone (temp zones too), sector, cluster or
/// highway, whatever their controller.
pub fn space(kind: u32) -> bool {
    kind == zone::global::VTABLE.rva
        || kind == sector::global::VTABLE.rva
        || kind == cluster::global::VTABLE.rva
        || kind == highway::global::VTABLE.rva
}

/// Append `bytes` as lowercase hex pairs at `out[at..]`, 0 ended; the new length.
fn hex_put(out: &mut [u8], mut at: usize, bytes: &[u8]) -> usize {
    for &b in bytes {
        out[at] = DIGITS[usize::from(b >> 4)];
        out[at + 1] = DIGITS[usize::from(b & 15)];
        at += 2;
    }
    out[at] = 0;
    at
}

/// For a NavigationController's object, both banks' first bytes in memory order and the read selector:
/// ` sel=N bank0=<hex> bank1=<hex>`, or empty for any other controller (C: world_static_banks).
pub fn banks_write(object: Address, out: &mut [u8]) {
    if let Some(first) = out.first_mut() {
        *first = 0;
    }
    let reader = reader();
    let Some(controller) = reader.read::<usize>(object.offset(positional::MOVEMENT_CONTROLLER)) else {
        return;
    };
    if controller == 0 {
        return;
    }
    let controller = Address::new(controller);
    let Some(vtable) = reader.read::<usize>(controller) else {
        return;
    };
    if vtable != image::address(navigation_controller::global::VTABLE.rva).value() {
        return;
    }
    let Some(slots) = reader.read::<usize>(controller.offset(navigation_controller::STATE_SLOTS)) else {
        return;
    };
    if slots == 0 {
        return;
    }
    let selector = reader
        .read::<u32>(image::address(navigation_controller::proposed::global::BANK_READ.rva))
        .unwrap_or(SELECTOR_UNREAD);
    let capacity = out.len();
    let mut row = Row::begin(out);
    row.append_text(" sel=").append_uint(selector);
    let mut at = row.length() as usize;
    for bank in 0..2usize {
        if at + 8 + BANK_BYTES * 2 >= capacity {
            break;
        }
        let mut row = Row::begin(&mut out[at..]);
        row.append_text(" bank").append_uint(bank as u32).append_text("=");
        at += row.length() as usize;
        let mut bytes = [0u8; BANK_BYTES];
        let from = Address::new(slots).offset(bank * pathing_state::BANK_SIZE as usize);
        if reader.read_into(from, &mut bytes) {
            at = hex_put(out, at, &bytes);
        } else {
            out[at] = b'x';
            at += 1;
            out[at] = 0;
        }
    }
}

/// The text of a published pose of `object` for view `bank`: `-` without one, `x` unreadable, else hex.
fn pose_text(object: Address, bank: usize) -> [u8; POSE_BYTES * 2 + 1] {
    let mut text = [0u8; POSE_BYTES * 2 + 1];
    let at = object.offset(component::VIEW0_POSE + bank * component::VIEW_CACHE_STRIDE);
    let reader = reader();
    match reader.read::<usize>(at) {
        Some(published) if published != 0 => {
            let mut bytes = [0u8; POSE_BYTES];
            if reader.read_into(Address::new(published), &mut bytes) {
                hex_put(&mut text, 0, &bytes);
            } else {
                text[0] = b'x';
            }
        }
        _ => text[0] = b'-',
    }
    text
}

/// Make the text buffer ready for a row: grown by doubling when under 1 KiB is left; false when memory fails.
fn buffer_room() -> bool {
    let statics = &STATE.statics;
    if statics.used.get() + ROW_ROOM <= statics.capacity.get() {
        return true;
    }
    let want = if statics.capacity.get() != 0 { statics.capacity.get() * 2 } else { FIRST_CAPACITY };
    let grown = match statics.buffer.get() {
        Some(old) => old.resize(want),
        None => CBlock::<x4::c::c_char>::allocate(want),
    };
    match grown {
        Some(block) => {
            statics.buffer.set(Some(block));
            statics.capacity.set(want);
            true
        }
        None => {
            statics.dropped.set(statics.dropped.get() + 1);
            false
        }
    }
}

/// One WORLD_STATIC row of `item` and its live `object`; counted dropped when it does not fit.
pub fn row_write(item: &Item, object: Address) {
    let statics = &STATE.statics;
    if !buffer_room() {
        return;
    }
    let current = reader().read::<u32>(image::address(component::global::VIEW_CACHE_INDEX.rva)).unwrap_or(0);
    let pose0 = pose_text(object, (current & 1) as usize);
    let pose1 = pose_text(object, ((current ^ 1) & 1) as usize);
    let mut banks = [0u8; BANKS_TEXT];
    banks_write(object, &mut banks);
    let buffer = statics.buffer.get().expect("world_static_buffer");
    let used = statics.used.get();
    let mut text = [0u8; ROW_ROOM];
    let mut row = Row::begin(&mut text);
    row.append_text("[X4LAN] NATIVE_GATE WORLD_STATIC tick=").append_u64(statics.tick.get());
    row.append_text(" id=").append_hex_u64_digits(item.saved, 16);
    row.append_text(" type=").append_hex(item.r#type);
    row.append_text(" parent=").append_hex_u64_digits(item.parent, 16);
    row.append_text(" created=").append_uint((item.saved >> 63) as u32);
    row.append_text(" view=").append_uint(current);
    row.append_text(" pose0=").append_chars(&pose0).append_text(" pose1=").append_chars(&pose1);
    row.append_chars(&banks).append_text("\r\n");
    let n = row.length();
    let written = (n.max(0) as usize + 1).min(ROW_ROOM);
    buffer.with_mut(|room| {
        for (to, from) in room[used..].iter_mut().zip(&text[..written]) {
            *to = *from as x4::c::c_char;
        }
    });
    if n > 0 && (n as usize) < statics.capacity.get() - used {
        statics.used.set(used + n as usize);
        statics.rows.set(statics.rows.get() + 1);
    } else {
        statics.dropped.set(statics.dropped.get() + 1);
    }
}
