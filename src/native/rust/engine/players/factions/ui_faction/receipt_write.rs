//! The receipt's part (every client reads the same world) and this client's capture refusals.
use x4::{Address, Row};

use super::c_api::{self, PLAYER_SLOTS};
use super::entity_read;
use super::rules_count::{Walk, count, notifications};
use super::state::STATE;
use super::types::{KIND_LETTER, KINDS, RING};

/// Slots of the receipt.
const SLOTS: usize = PLAYER_SLOTS as usize;

/// The receipt's part "UIFAC_1:b<counter>.<size>,f..,t..;<slot b.f.t>,..;w<3 flags>.<loadout bits>;h<hash>" ('x'
/// no faction, '?' unreadable, 'w-' no player): its length, 0 when it does not fit (uifac_frame_text).
pub fn frame_text(out: &mut [u8], with_hash: bool) -> i32 {
    let capacity = out.len();
    let mut factions = [Address::NULL; SLOTS];
    let mut walks: [Walk; KINDS] = core::array::from_fn(|_| Walk { counts: [0; SLOTS], counter: 0, size: 0 });
    let mut ok = [false; KINDS];
    let mut s = 1u32;
    while s <= c_api::slot_count() && s <= PLAYER_SLOTS {
        factions[(s - 1) as usize] = c_api::slot_faction(s);
        s += 1;
    }
    let mut row = Row::begin(out);
    row.append_text("UIFAC_1:");
    let fits = |row: &Row<'_>| !row.is_empty() && row.len() < capacity;
    let mut k = 1usize;
    while k < KINDS && fits(&row) {
        ok[k] = count(k as u32, &factions, &mut walks[k]);
        row.append_text(if k > 1 { "," } else { "" }).append_char(KIND_LETTER[k]);
        if ok[k] {
            row.append_int(walks[k].counter).append_text(".").append_u64(walks[k].size);
        } else {
            row.append_text("?");
        }
        k += 1;
    }
    let mut s = 0u32;
    while s < c_api::slot_count() && s < PLAYER_SLOTS && fits(&row) {
        row.append_text(if s != 0 { "," } else { ";" });
        if factions[s as usize].is_null() {
            row.append_text("x");
            s += 1;
            continue;
        }
        let mut k = 1usize;
        while k < KINDS && fits(&row) {
            row.append_text(if k > 1 { "." } else { "" });
            if ok[k] {
                row.append_uint(walks[k].counts[s as usize]);
            } else {
                row.append_text("?");
            }
            k += 1;
        }
        s += 1;
    }
    let mut flags = [0u8; 3];
    let mut loadout = 0u32;
    if fits(&row) {
        if entity_read::read(&mut flags, &mut loadout) {
            row.append_text(";w")
                .append_uint(u32::from(flags[0] != 0))
                .append_uint(u32::from(flags[1] != 0))
                .append_uint(u32::from(flags[2] != 0))
                .append_text(".")
                .append_hex_digits(loadout, 8);
        } else {
            row.append_text(";w-");
        }
    }
    if c_api::settings_armed() != 0 && fits(&row) {
        let mut more = 0;
        row.write_part(|rest| {
            more = c_api::settings_frame_text(rest);
            more
        });
        if more == 0 {
            return 0;
        }
    }
    if fits(&row) {
        row.append_text(";n");
        match notifications() {
            Ok(Some(summary)) => {
                row.append_uint(summary.count)
                    .append_text(".")
                    .append_uint(summary.enabled)
                    .append_text(".")
                    .append_hex_digits(summary.hash, 8);
            }
            Ok(None) => {
                row.append_text("-");
            }
            Err(()) => {
                row.append_text("?");
            }
        }
    }
    if with_hash && fits(&row) {
        row.append_text(";h").append_hex64(STATE.hash.get());
    }
    if fits(&row) { row.len() as i32 } else { 0 }
}

/// The refusals since the last call, "tick:what:why,...", emptying the ring; the length.
pub fn refusals_text(out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let mut n = 0usize;
    out[0] = 0;
    while STATE.ring_tail.get() != STATE.ring_head.get() {
        let r = STATE.ring.at((STATE.ring_tail.get() % RING) as usize);
        let more = {
            let mut row = Row::begin(&mut out[n..]);
            row.append_text(if n != 0 { "," } else { "" })
                .append_u64(r.tick)
                .append_text(":")
                .append_ctext(r.what)
                .append_text(":")
                .append_ctext(r.why);
            row.length()
        };
        if more < 0 || more as usize >= capacity - n {
            break;
        }
        n += more as usize;
        STATE.ring_tail.set(STATE.ring_tail.get().wrapping_add(1));
    }
    n as i32
}
