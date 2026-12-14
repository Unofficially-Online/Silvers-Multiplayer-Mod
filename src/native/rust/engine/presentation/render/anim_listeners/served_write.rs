//! Served posts: each into the digest (FNV-1a) and the ring; a ring entry as an ANIM_SERVED_ROW.
use x4::{Address, Ordering, Row};

use super::c_api::{self, Frames};
use super::cache_find::image_rva;
use super::owner_find::owner;
use super::state::STATE;
use super::types::{FNV_PRIME, LISTENERS_HASHED, RING, ROW_CLASSES, ROW_FRAMES};

/// FNV-1a of `bytes` continuing `hash` (C: animl_fnv).
fn fnv(mut hash: u64, bytes: &[u8]) -> u64 {
    for byte in bytes {
        hash ^= u64::from(*byte);
        hash = hash.wrapping_mul(FNV_PRIME);
    }
    hash
}

/// What one served post was.
pub struct Served<'a> {
    /// The animation controller.
    pub controller: Address,
    /// The waiting listeners' vector begin.
    pub begin: usize,
    /// Its end.
    pub end: usize,
    /// The state set (its first word is noted).
    pub state: Address,
    /// The view scope of the call.
    pub scope: u32,
    /// The call's stack.
    pub frames: Frames<'a>,
}

/// One served post into the digest and the ring: the listeners' classes in their waiting order; a class is its
/// vtable's RVA, 0 outside the image (C: animl_note_served).
pub fn note_served(post: &Served) {
    let tick = x4::gate::tick();
    let count = (post.end.wrapping_sub(post.begin) as isize / size_of::<usize>() as isize) as u64;
    let mut hash = STATE.served_digest.get();
    let state_word = if post.state.is_null() { 0 } else { post.state.read::<u64>().unwrap_or(0) };
    hash = fnv(hash, &tick.to_le_bytes());
    hash = fnv(hash, &state_word.to_le_bytes());
    hash = fnv(hash, &post.scope.to_le_bytes());
    hash = fnv(hash, &count.to_le_bytes());
    let mut classes = [0u32; ROW_CLASSES];
    let mut kept = 0;
    let mut at = post.begin;
    let last = post.begin.wrapping_add(LISTENERS_HASHED * size_of::<usize>());
    while at < post.end && at < last {
        let listener = Address::new(at).read::<usize>().unwrap_or(0);
        let vtable = if listener == 0 { None } else { Address::new(listener).read::<usize>() };
        let rva = vtable.and_then(image_rva).map_or(0u64, u64::from);
        hash = fnv(hash, &rva.to_le_bytes());
        if kept < ROW_CLASSES {
            classes[kept] = rva as u32;
            kept += 1;
        }
        at += size_of::<usize>();
    }
    let mut frames = [0u32; ROW_FRAMES];
    let mut k = 0;
    for frame in post.frames.iter() {
        if k >= ROW_FRAMES {
            break;
        }
        if let Some(rva) = image_rva(frame) {
            frames[k] = rva;
            k += 1;
        }
    }
    let owner_id = owner(post.controller);
    let index = STATE.served.fetch_add(1, Ordering::SeqCst);
    let row = &STATE.ring[(index as u64 % RING as u64) as usize];
    row.tick.set(tick);
    row.state.set(state_word);
    row.owner.set(owner_id);
    row.scope.set(post.scope);
    row.count.set(count as u32);
    row.classes.set(classes);
    row.frames.set(frames);
    STATE.served_digest.set(hash);
}

/// Served post `index` as an ANIM_SERVED_ROW; 0 when not there yet (C: animl_row_text).
pub fn row_text(index: u64, row: &mut Row) -> i32 {
    let count = STATE.served.load(Ordering::SeqCst);
    if index as i64 >= count {
        return 0;
    }
    if count > RING as i64 && index < (count - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let entry = &STATE.ring[(index % RING as u64) as usize];
    let (tick, state_word, owner_id, scope, listeners) =
        (entry.tick.get(), entry.state.get(), entry.owner.get(), entry.scope.get(), entry.count.get());
    let (classes, frames) = (entry.classes.get(), entry.frames.get());
    let mut klass = c_api::world_key_none();
    let key = if owner_id != 0 { c_api::world_identity_key(owner_id, &mut klass) } else { 0 };
    row.u64("index", index);
    row.u64("tick", tick);
    row.hex64("state", state_word);
    row.hex64("key", key);
    row.uint("klass", klass);
    row.uint("scope", scope);
    row.uint("n", listeners);
    row.key("classes");
    for (i, class) in classes.iter().enumerate() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_hex(*class);
    }
    row.key("frames");
    for (i, frame) in frames.iter().enumerate() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_hex(*frame);
    }
    row.end()
}
