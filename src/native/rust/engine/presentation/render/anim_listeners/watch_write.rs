//! Anim watch (diagnostic): every set-state of an animation whose owner is a watched object, or lies under one,
//! is an ANIM_SET_ROW (tick, the owner's portable key, the state, the scope, eight X4 return addresses). Nothing is
//! changed by it.
use x4::data::component;
use x4::{Address, Ordering, Row};

use super::c_api::{self, Frames};
use super::cache_find::{image_rva, under_cache};
use super::owner_find::owner;
use super::state::STATE;
use super::types::{FRAMES, SCOPE_CACHE_BUILD, WATCH_DEPTH, WATCH_FRAMES, WATCH_RING};

/// The owner or one of its parents is watched (C: animw_note's walk).
fn watched(owner_id: u64) -> bool {
    let mut at = c_api::join_object(owner_id);
    let mut depth = 0;
    let mut hit = false;
    while !at.is_null() && depth < WATCH_DEPTH && !hit {
        let Some(id) = at.offset(component::RUNTIME_ID.offset).read::<u64>() else {
            break;
        };
        let count = STATE.watch_count.get() as usize;
        if STATE.watch.get().iter().take(count).any(|watched| *watched == id) {
            hit = true;
        }
        let Some(up) = at.offset(component::PARENT.offset).read::<usize>() else {
            break;
        };
        at = Address::new(up);
        depth += 1;
    }
    hit
}

/// One set-state: a row when its owner or one of its parents is watched (C: animw_note).
pub fn note(controller: Address, state: Address) {
    let owner_id = owner(controller);
    if owner_id == 0 || !watched(owner_id) {
        return;
    }
    let state_word = if state.is_null() { 0 } else { state.read::<u64>().unwrap_or(0) };
    let mut frames = [0usize; FRAMES];
    let got = match STATE.capture_test.get() {
        Some(test) => c_api::capture_of_test(test, &mut frames),
        None => c_api::capture_rtl(&mut frames),
    };
    let scope = c_api::view_scope();
    let row_scope = if scope != c_api::SCOPE_NONE {
        scope
    } else if under_cache(&Frames::Ours(&frames[..got])) {
        SCOPE_CACHE_BUILD
    } else {
        0
    };
    let mut kept = [0u32; WATCH_FRAMES];
    let mut k = 0;
    for &frame in &frames[..got] {
        if k >= WATCH_FRAMES {
            break;
        }
        if let Some(rva) = image_rva(frame) {
            kept[k] = rva;
            k += 1;
        }
    }
    let index = STATE.watch_rows.fetch_add(1, Ordering::SeqCst);
    let row = &STATE.watch_ring[(index as u64 % WATCH_RING as u64) as usize];
    row.tick.set(x4::gate::tick());
    row.owner.set(owner_id);
    row.state.set(state_word);
    row.scope.set(row_scope);
    row.frames.set(kept);
}

/// Row `index` as an ANIM_SET_ROW; 0 when not there yet (C: animw_row_text).
pub fn row_text(index: u64, row: &mut Row) -> i32 {
    let count = STATE.watch_rows.load(Ordering::SeqCst);
    if index as i64 >= count {
        return 0;
    }
    if count > WATCH_RING as i64 && index < (count - WATCH_RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let entry = &STATE.watch_ring[(index % WATCH_RING as u64) as usize];
    let (tick, owner_id, state_word, scope, frames) =
        (entry.tick.get(), entry.owner.get(), entry.state.get(), entry.scope.get(), entry.frames.get());
    let mut klass = c_api::world_key_none();
    let key = c_api::world_identity_key(owner_id, &mut klass);
    row.u64("index", index);
    row.u64("tick", tick);
    row.hex64("key", key);
    row.hex64("state", state_word);
    row.uint("scope", scope);
    row.key("frames");
    for (i, frame) in frames.iter().enumerate() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_hex(*frame);
    }
    row.end()
}
