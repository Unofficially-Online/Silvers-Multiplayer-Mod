//! Cue keys. A static cue's key is the FNV-1a 64 of its path "<script>.<root>.<...>.<cue>"
//! (determinism/scripts/md/cue_name.h's, shared with the modules' cue names). An instance's key is its static cue's
//! key, its root instance's key (the root's creator's key mixed with the root's index among the creator's created
//! instances) and an ordinal of its sub-cue slots from the root down. A refusal names its check and the fields it
//! read in the refusal note.
use x4::Address;
use x4::data::cue;
use x4::lockstep::mix;

use super::c_api::{Engine, cue_path, note, reader};
use super::keys_cache::{Cache, append, cache_get, cache_put, created_of, sub_cues_of, vector_index};
use super::types::MdRecord;

/// Our bound on the parents from a cue up to its root (C's JOIN_CUE_DEPTH).
pub const CUE_DEPTH: u32 = 64;

/// Our bound on the creators from a root instance up to a static cue (C's JOIN_CUE_CREATORS).
pub const CUE_CREATORS: u32 = 8;

/// The path text's buffer (C's char text[512]).
const PATH_TEXT: usize = 512;

/// A pointer-sized field of the cue at `at` (None: unreadable).
fn field(at: usize, offset: usize) -> Option<usize> {
    reader().read::<usize>(Address::new(at).offset(offset))
}

/// C's join_static_path: the static cue `s`'s path key and, with `out`, its path text appended there as a row
/// text; the cache serves (and keeps) only calls without `out`. None with the refusal note naming the check.
pub fn static_path(e: Engine, s: usize, out: Option<&mut [u8]>) -> Option<u64> {
    if out.is_none()
        && let Some(key) = cache_get(Cache::Statics, s)
    {
        return Some(key);
    }
    let mut text = [0u8; PATH_TEXT];
    let key = match out {
        Some(out) => {
            if let Some(first) = out.first_mut() {
                *first = 0;
            }
            let key = cue_path(e.cue_vtable(), s, Some(&mut text))?;
            let length = text.iter().position(|&b| b == 0).unwrap_or(PATH_TEXT);
            append(out, 0, &text[..length]);
            key
        }
        None => {
            let key = cue_path(e.cue_vtable(), s, None)?;
            cache_put(Cache::Statics, s, key);
            key
        }
    };
    Some(key)
}

/// C's join_static_key: the static cue `s`'s path key (cached).
pub fn static_key(e: Engine, s: usize) -> Option<u64> {
    static_path(e, s, None)
}

/// C's join_cue_key: a cue's key, state and activation into `r`; false with the refusal note naming the check.
pub fn cue_key(e: Engine, at: usize, r: &mut MdRecord) -> bool {
    cue_ident(e, at, r, 0)
}

/// C's join_cue_ident: the cue's vtable, static cue, state and activation, its static cue's key; an instance's
/// sub-cue ordinal and root key too (`depth`: creators walked so far).
fn cue_ident(e: Engine, at: usize, r: &mut MdRecord, depth: u32) -> bool {
    let vtable = field(at, 0);
    if vtable != Some(e.cue_vtable()) {
        return note(|row| {
            row.append_text("check=cue_vtable,cue=").append_hex_u64(at as u64);
            row.append_text(",vtable=").append_hex_u64(vtable.unwrap_or(0) as u64);
        });
    }
    let def = field(at, cue::DEFINITION).unwrap_or(0);
    if def == 0 {
        return note(|row| {
            row.append_text("check=def,cue=").append_hex_u64(at as u64);
            row.append_text(",def=").append_hex_u64(def as u64);
        });
    }
    if !state_read(at, r) {
        return note(|row| {
            row.append_text("check=state,cue=").append_hex_u64(at as u64);
        });
    }
    r.name = 0;
    r.root = 0;
    r.ordinal = 0;
    let Some(name) = static_key(e, def) else {
        return false;
    };
    r.name = name;
    if def == at {
        return true;
    }
    let root = field(at, cue::ROOT).unwrap_or(0);
    if root == 0 {
        return note(|row| {
            row.append_text("check=root,cue=").append_hex_u64(at as u64);
            row.append_text(",def=").append_hex_u64(def as u64);
            row.append_text(",root=").append_hex_u64(root as u64);
        });
    }
    let Some((path, up)) = slots_path(at, root) else {
        return false;
    };
    if up != 0 {
        r.ordinal = (path >> 32) as u32 | 1;
    }
    match root_key(e, root, depth) {
        Some(key) => {
            r.root = key;
            true
        }
        None => false,
    }
}

/// The cue's state and activation into `r` (C's two reads into the record: the state stays when only the
/// activation is unreadable); false when either is unreadable.
fn state_read(at: usize, r: &mut MdRecord) -> bool {
    let read = reader();
    let Some(state) = read.read::<u32>(Address::new(at).offset(cue::STATE)) else {
        return false;
    };
    r.state = state;
    let Some(activation) = read.read::<u64>(Address::new(at).offset(cue::ACTIVATION)) else {
        return false;
    };
    r.activation = activation;
    true
}

/// The sub-cue slots from the cue up to its root mixed into one path, and how many levels; None with the refusal
/// note (a parent unreadable, NULL or past CUE_DEPTH; a slot not found).
fn slots_path(at: usize, root: usize) -> Option<(u64, u32)> {
    let mut path: u64 = 0;
    let mut up: u32 = 0;
    let mut cur = at;
    while cur != root {
        up += 1;
        let parent = if up > CUE_DEPTH { 0 } else { field(cur, cue::PARENT).unwrap_or(0) };
        if parent == 0 {
            note(|row| {
                row.append_text("check=parent,cue=").append_hex_u64(at as u64);
                row.append_text(",at=").append_hex_u64(cur as u64);
                row.append_text(",parent=").append_hex_u64(parent as u64);
                row.append_text(",root=").append_hex_u64(root as u64);
                row.append_text(",depth=").append_uint(up);
            });
            return None;
        }
        let (slot, slots) = vector_index(sub_cues_of(parent), cur, false);
        if slot < 0 {
            note(|row| {
                row.append_text("check=slot,cue=").append_hex_u64(at as u64);
                row.append_text(",at=").append_hex_u64(cur as u64);
                row.append_text(",parent=").append_hex_u64(parent as u64);
                row.append_text(",root=").append_hex_u64(root as u64);
                row.append_text(",slots=").append_uint(slots);
                row.append_text(",why=").append_int(slot as i32);
            });
            return None;
        }
        path = mix(path ^ (slot as u64).wrapping_add(1));
        cur = parent;
    }
    Some((path, up))
}

/// C's join_root_key: a root instance's key, its creator's key mixed with its index among the creator's created
/// instances (cached once computed); None with the refusal note naming the check.
fn root_key(e: Engine, root: usize, depth: u32) -> Option<u64> {
    if let Some(key) = cache_get(Cache::Roots, root) {
        return Some(key);
    }
    let creator = field(root, cue::CREATOR).unwrap_or(0);
    if creator == 0 {
        note(|row| {
            row.append_text("check=creator,root=").append_hex_u64(root as u64);
            row.append_text(",creator=").append_hex_u64(creator as u64);
        });
        return None;
    }
    let (index, created) = vector_index(created_of(creator), root, true);
    if index < 0 {
        note(|row| {
            row.append_text("check=creator_index,root=").append_hex_u64(root as u64);
            row.append_text(",creator=").append_hex_u64(creator as u64);
            row.append_text(",created=").append_uint(created);
            row.append_text(",why=").append_int(index as i32);
        });
        return None;
    }
    let creator_def = field(creator, cue::DEFINITION).unwrap_or(0);
    if creator_def == 0 {
        note(|row| {
            row.append_text("check=creator_def,root=").append_hex_u64(root as u64);
            row.append_text(",creator=").append_hex_u64(creator as u64);
            row.append_text(",def=").append_hex_u64(creator_def as u64);
        });
        return None;
    }
    let creator_key =
        if creator_def == creator { static_key(e, creator)? } else { instance_key(e, root, creator, depth)? };
    let key = mix(creator_key ^ mix((index as u64).wrapping_add(1))) | 1;
    cache_put(Cache::Roots, root, key);
    Some(key)
}

/// A creator that is an instance itself: its own key parts mixed (name, root, ordinal), at most CUE_CREATORS
/// creators up; None with the refusal note.
fn instance_key(e: Engine, root: usize, creator: usize, depth: u32) -> Option<u64> {
    if depth >= CUE_CREATORS {
        note(|row| {
            row.append_text("check=creator_depth,root=").append_hex_u64(root as u64);
            row.append_text(",creator=").append_hex_u64(creator as u64);
            row.append_text(",depth=").append_uint(depth);
        });
        return None;
    }
    let mut c = MdRecord::default();
    if !cue_ident(e, creator, &mut c, depth + 1) {
        return None;
    }
    Some(mix(c.name ^ mix(c.root ^ ((u64::from(c.ordinal) << 1) | 1))))
}
