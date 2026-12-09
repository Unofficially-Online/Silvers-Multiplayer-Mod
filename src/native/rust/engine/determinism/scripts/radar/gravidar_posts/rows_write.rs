//! The GRAVIDAR_POST_ROW rows: one post, with its added, removed and edge contacts.
use core::ffi::c_int;

use x4::Row;

use super::state::{FOUND, Item, KEY_CREATED, KEY_NONE, KEY_SAVED, LIST, PROBE, PostRow, RING, STATE};

/// The text of a buffer up to its first 0.
fn text(buffer: &[u8]) -> &[u8] {
    let end = buffer.iter().position(|&b| b == 0).unwrap_or(buffer.len());
    &buffer[..end]
}

/// The letter of a key class: s saved, c created, u unmapped.
fn klass_char(klass: u32) -> u8 {
    if klass == KEY_SAVED {
        b's'
    } else if klass == KEY_CREATED {
        b'c'
    } else {
        b'u'
    }
}

/// A gathered item's values: position, distance, bound, visibility, size, flags, zone and width.
fn list_values(list: &mut Row<'_>, t: &Item) {
    list.append_text("{p=");
    list.append_hex_digits(t.pos[0], 8);
    list.append_text(",");
    list.append_hex_digits(t.pos[1], 8);
    list.append_text(",");
    list.append_hex_digits(t.pos[2], 8);
    list.append_text(" d=");
    list.append_hex_digits(t.distance, 8);
    list.append_text(" b=");
    list.append_hex_digits(t.bound, 8);
    list.append_text(" v=");
    list.append_hex_digits(t.visibility, 8);
    list.append_text(" s=");
    list.append_hex_digits(t.size, 8);
    list.append_text(" fl=");
    list.append_hex(u32::from(t.flags));
    list.append_text(" z=");
    list.append_uint(t.group);
    list.append_char(if t.wide != 0 { b'w' } else { b'n' });
    list.append_text("}");
}

/// The items as a list; 0 for none, -1 when cut.
pub fn list(out: &mut [u8], items: &[Item], count: u32) -> c_int {
    let shown = (count as usize).min(LIST);
    if !out.is_empty() {
        out[0] = 0;
    }
    if shown == 0 {
        return 0;
    }
    let mut list = Row::begin(out);
    for (i, t) in items.iter().take(shown).enumerate() {
        list.append_text(if i != 0 { "," } else { "" });
        if t.klass == KEY_NONE {
            list.append_text("u:");
            list.append_hex_u64(t.key);
            list.append_text("/");
            list.append_hex_digits(t.class_rva, 8);
        } else {
            list.append_char(klass_char(t.klass));
            list.append_text(":");
            list.append_hex64(t.key);
        }
        if t.state & FOUND == 0 {
            list.append_text("{z=-}"); // not gathered by this scan
            continue;
        }
        list_values(&mut list, t);
    }
    list.end_or_negative()
}

/// A post row's zone: group/groups and w (wide) or n when the unit was gathered, else -.
fn zone_text(zone: &mut Row<'_>, r: &PostRow) {
    if r.state & FOUND != 0 {
        zone.append_uint(r.group);
        zone.append_text("/");
        zone.append_uint(r.groups);
        zone.append_char(if r.wide != 0 { b'w' } else { b'n' });
    } else {
        zone.append_text("-");
    }
}

/// Row `index` of the `count` rows written (the caller loaded the count once and checked `index < count`): 0 when a list is cut.
pub fn row(row: &mut Row<'_>, index: u64, count: i64) -> c_int {
    if count > RING as i64 && index < (count - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = STATE.ring.at((index % RING as u64) as usize);
    STATE.list_text.with_mut(|texts| STATE.zone_text.with_mut(|zone| full_row(row, index, &r, texts, zone)))
}

/// A ring row that was not evicted, formatted over the module's text buffers.
fn full_row(row: &mut Row<'_>, index: u64, r: &PostRow, texts: &mut [[u8; 1536]], zone: &mut [u8]) -> c_int {
    let [plus, minus, edge] = texts else { return 0 };
    if list(plus, &r.plus, r.added) < 0
        || list(minus, &r.minus, r.removed) < 0
        || list(edge, &r.edge, r.edges) < 0
    {
        return 0;
    }
    zone_text(&mut Row::begin(zone), r);
    row.u64("index", index);
    row.u64("tick", r.tick);
    row.key("unit");
    row.append_char(klass_char(u32::from(r.unit_klass)));
    row.append_text(":");
    row.append_hex64(r.unit);
    row.key("sizes");
    row.append_uint(r.old);
    row.append_text("/");
    row.append_uint(r.now);
    row.uint("added", r.added);
    row.uint("removed", r.removed);
    row.hex64("time", r.time);
    row.key("a");
    row.append_text("{p=");
    row.append_hex_digits(r.pos[0], 8);
    row.append_text(",");
    row.append_hex_digits(r.pos[1], 8);
    row.append_text(",");
    row.append_hex_digits(r.pos[2], 8);
    row.hex_digits("r", r.range, 8);
    row.hex_digits("f", r.factor, 8);
    row.hex_digits("s", r.size, 8);
    row.hex_digits("v", r.visibility, 8);
    row.hex("fl", u32::from(r.flags));
    row.key("z");
    row.append_chars(text(zone));
    row.append_text("}");
    row.chars("plus", text(plus));
    row.chars("minus", text(minus));
    row.chars("edge", text(edge));
    if r.state & PROBE != 0 {
        row.text("probe", "1");
    }
    row.end()
}
