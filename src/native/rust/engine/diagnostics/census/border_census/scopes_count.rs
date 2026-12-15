//! One script scope entered: its kind, and the pair's row when it crosses.
use x4::data::{md_value, script_event_record};
use x4::{Address, gate, registry};

use super::c_api::{self, SCRIPT_RNG_AI, SR_EXEC, SR_RANGE, ScriptRngFrame};
use super::sectors_find::{frame_sector, sector_of};
use super::state::{Kind, NAME_BYTES, Pair, ROWS, STATE};

/// Pair table probes before a pair counts as not found.
const PROBES: u32 = 64;
/// The FNV-1a 64-bit offset basis of the pair key.
const FNV_BASIS: u64 = 0xcbf2_9ce4_8422_2325;
/// The FNV-1a 64-bit prime of the pair key.
const FNV_PRIME: u64 = 0x0100_0000_01b3;
/// Bytes read of an event record: keyword, value type, the first value's payload.
const RECORD_BYTES: usize = 24;

/// A frame's script name for a row, blanks as '_'; "-" without a frame.
fn name_copy(frame: Option<&ScriptRngFrame>) -> [u8; NAME_BYTES] {
    let name: &[u8] = match frame {
        None => b"-",
        Some(f) if f.id.name[0] != 0 => &f.id.name,
        Some(f) => match f.owner() {
            Some(owner) if owner.id.local == f.id.local => &owner.id.name,
            _ => b"",
        },
    };
    let length = name.iter().position(|&b| b == 0).unwrap_or(name.len()).min(NAME_BYTES - 1);
    let mut out = [0u8; NAME_BYTES];
    for (slot, &b) in out.iter_mut().zip(&name[..length]) {
        *slot = if b == b' ' { b'_' } else { b };
    }
    out
}

/// The keyword and the first object (a component) of a delivered event's record.
fn event_object(record: usize) -> (u32, u64) {
    let (mut keyword, mut object) = (0u32, 0u64);
    let mut bytes = [0u8; RECORD_BYTES];
    if record != 0 && c_api::script_rng_read_bytes(Address::new(record), &mut bytes) != 0 {
        let start = script_event_record::KEYWORD;
        let mut key = [0; 4];
        key.copy_from_slice(&bytes[start..start + 4]);
        keyword = u32::from_ne_bytes(key);
        let tag_at = script_event_record::FIRST_VALUE_TYPE;
        let tag =
            u32::from_ne_bytes([bytes[tag_at], bytes[tag_at + 1], bytes[tag_at + 2], bytes[tag_at + 3]]);
        if tag == md_value::proposed::TYPE_COMPONENT {
            let at = script_event_record::FIRST_VALUE_ID;
            let mut word = [0u8; 8];
            word.copy_from_slice(&bytes[at..at + 8]);
            object = u64::from_ne_bytes(word);
        }
    }
    (keyword, object)
}

/// The sector of a delivered event's first object through X4's registry; 0 without one.
fn object_sector(object: u64) -> u64 {
    let map = registry::map_loaded();
    if object == 0 || map.is_null() {
        return 0;
    }
    match registry::find_in(map, object, registry::FIND_MODE_COMPONENT) {
        Some(found) => sector_of(found.address().value()),
        None => 0,
    }
}

/// The kind of an AI script entered by an event (a message across a border or not).
fn event_kind(f: &ScriptRngFrame, object: u64) -> Kind {
    let a = object_sector(object);
    let b = frame_sector(f);
    if a == 0 || b == 0 {
        Kind::EV_NONE
    } else if a == b {
        Kind::EV_SAME
    } else {
        Kind::EV_OTHER
    }
}

/// The kind of a scope run inside another script's scope.
fn nested_kind(f: &ScriptRngFrame, p: &ScriptRngFrame, ai: bool) -> Kind {
    if ai && p.id.kind == SCRIPT_RNG_AI {
        let a = frame_sector(p);
        let b = frame_sector(f);
        if a == 0 || b == 0 {
            Kind::AI_NONE
        } else if a == b {
            Kind::AI_SAME
        } else {
            Kind::AI_OTHER
        }
    } else if ai {
        Kind::MD_AI
    } else if p.id.kind == SCRIPT_RNG_AI {
        Kind::AI_MD
    } else {
        Kind::MD_MD
    }
}

/// The pair's key from both names, the keyword and the kind.
fn pair_key(from: &[u8; NAME_BYTES], to: &[u8; NAME_BYTES], keyword: u32, kind: Kind) -> u64 {
    let mut key = FNV_BASIS;
    for name in [from, to] {
        for &c in name.iter().take_while(|&&c| c != 0) {
            key = (key ^ u64::from(c)).wrapping_mul(FNV_PRIME);
        }
    }
    c_api::lockstep_mix(key ^ (u64::from(keyword) << 8) ^ u64::from(kind.value())) | 1
}

/// The pair's row: counted when known, created when new; the full counter when no row is free.
fn pair_note(key: u64, keyword: u32, kind: Kind, from: [u8; NAME_BYTES], to: [u8; NAME_BYTES]) {
    let Some(table) = STATE.table.get() else { return };
    let mut s = (key as u32) as usize & (ROWS - 1);
    for _ in 0..PROBES {
        let mut row = table.at(s);
        if row.key == key {
            row.count = row.count.wrapping_add(1);
            table.set_at(s, row);
            return;
        }
        if row.key == 0 {
            row = Pair {
                key,
                count: 1,
                first: gate::tick(),
                keyword,
                kind: kind.value() as u8,
                from,
                to,
                pad: [0; 3],
            };
            table.set_at(s, row);
            STATE.used.bump();
            return;
        }
        s = (s + 1) & (ROWS - 1);
    }
    STATE.full.set(STATE.full.get().wrapping_add(1));
}

/// One script scope entered: its kind, and the pair's row when it crosses.
pub fn note(f: &ScriptRngFrame, source: u32, record: usize) {
    let parent = f.parent();
    if let Some(p) = parent
        && p.id.local == f.id.local
        && f.id.local != 0
    {
        return; // the same script's own nested run
    }
    let ai = f.id.kind == SCRIPT_RNG_AI;
    let event = source != SR_EXEC && source != SR_RANGE;
    let (keyword, object) = if event { event_object(record) } else { (0, 0) };
    let kind = match parent {
        Some(p) if p.id.kind != 0 => nested_kind(f, p, ai),
        _ if !event => {
            STATE.counts.bump_at(Kind::RUN.value() as usize);
            return;
        }
        _ if !ai => Kind::EV_MD,
        _ => event_kind(f, object),
    };
    STATE.counts.bump_at(kind.value() as usize);
    let from = name_copy(parent);
    let to = name_copy(Some(f));
    pair_note(pair_key(&from, &to, keyword, kind), keyword, kind, from, to);
}
