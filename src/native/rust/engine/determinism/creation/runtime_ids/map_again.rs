//! Reuse the ID table after a return to the menu. The caller holds the registry lock. Keep the menu
//! below the common base, then rebuild the first bank in slot order at the next session's start.
use x4::data::{id_registry::proposed as layout, universe_id_map_bucket};
use x4::{Address, CText};

use super::map_read::{self, next_of, prev_of};
use super::state::STATE;
use super::types::{BLOCK_COUNT, BLOCK_LAST, MODE_SET};

/// Return the skipped slots once, only when the three links still have the expected endpoints.
pub fn give_low(map: Address) -> bool {
    let skipped = STATE.skipped.get();
    let enabled = STATE.again_on.get() != 0 && STATE.mode.get() == MODE_SET;
    if !enabled || skipped == 0 || STATE.low_given.get() != 0 {
        return false;
    }
    let low = STATE.head_before.get();
    let high = STATE.base.get().wrapping_sub(1);
    let head = map_read::field(map, layout::HEAD);
    let (Some(first), Some(last), Some(next)) = (
        map_read::slot(map, low),
        map_read::slot(map, high),
        (head > high).then(|| map_read::slot(map, head)).flatten(),
    ) else {
        return false;
    };
    if map_read::slot_used(map, low)
        || map_read::slot_used(map, high)
        || prev_of(first.load_plain()) != 0
        || next_of(last.load_plain()) != STATE.base.get()
        || prev_of(next.load_plain()) != 0
    {
        return false;
    }
    last.store_plain(u64::from(prev_of(last.load_plain())) | (u64::from(head) << 32));
    next.store_plain((u64::from(next_of(next.load_plain())) << 32) | u64::from(high));
    map_read::set_field(map, layout::HEAD, low);
    map_read::set_field(map, layout::FREE, map_read::field(map, layout::FREE).wrapping_add(skipped));
    STATE.low_given.set(skipped);
    true
}

/// Each bucket has three used bits, at intervals of four in the high half.
fn live_count(flags: u32) -> u32 {
    ((flags >> universe_id_map_bucket::proposed::FLAGS_FIRST_BIT) & 0x111).count_ones()
}

/// The head the rebuild starts from (0 with the stage: refused): today's, or after a foreign universe its
/// floor, 1 + the highest used slot below the base (1 when none). C's rid_again_from.
fn again_from(map: Address, base: u32) -> u32 {
    let mut head = map_read::counts(map).head;
    let foreign = STATE.again_foreign.get();
    if foreign != 0 {
        STATE.floor_heads.set(u64::from(head) << 32);
        STATE.again_foreign.set(if (head == 0 || head > base) && base != 0 { 3 } else { 2 });
    }
    if STATE.again_foreign.get() == 3 {
        STATE.stage.set(CText::of(c"again_floor"));
        let top = (base - 1).min(BLOCK_LAST);
        head = (1..=top).rev().find(|&slot| map_read::slot_used(map, slot)).map_or(1, |slot| slot + 1);
    }
    STATE.stage.set(CText::of(c"again_head"));
    if head == 0 || head > base || map_read::slot(map, head).is_none() { 0 } else { head }
}

/// No refusal left: the heads for the status row; a floor becomes the head (C's rid_again_mark).
fn again_mark(map: Address, head: u32) {
    if STATE.again_foreign.get() > 1 {
        STATE.floor_heads.set(STATE.floor_heads.get() | u64::from(head));
    }
    if STATE.again_foreign.get() == 3 {
        map_read::set_field(map, layout::HEAD, head);
    }
}

/// Check every later bank before writing anything. Detach those banks without freeing the old allocations.
pub fn rebuild(map: Address, base: u32) -> bool {
    let head = again_from(map, base);
    if head == 0 {
        return false;
    }
    STATE.stage.set(CText::of(c"again_used"));
    STATE.again_used.set(0);
    STATE.again_blocks.set(0);
    let mut used = 0u32;
    for slot in head..=BLOCK_LAST {
        used += u32::from(map_read::slot_used(map, slot));
    }
    let bank = |b: u32| map.offset(layout::BANKS + b as usize * 8);
    for b in 1..BLOCK_COUNT {
        let start = bank(b).load_plain::<Address>();
        if start.is_null() {
            continue;
        }
        STATE.again_blocks.set(STATE.again_blocks.get() + 1);
        for k in 0..layout::UNIVERSE_ID_BLOCK_BYTES / layout::GROUP_SIZE {
            let flags = start.offset((k * layout::GROUP_SIZE) as usize + layout::GROUP_FLAGS);
            used += live_count(flags.load_plain());
        }
    }
    STATE.again_used.set(used);
    let floored = STATE.again_foreign.get() == 3;
    if used != 0 && (STATE.again_evict.get() == 0 || floored) {
        // Past a floor: never evicted.
        if floored {
            STATE.stage.set(CText::of(c"again_foreign_used"));
        }
        return false;
    }
    again_mark(map, head);
    if used != 0 {
        for slot in head..=BLOCK_LAST {
            if map_read::slot_used(map, slot) {
                let (bucket, index) = map_read::bucket(map, slot).expect("the validated first bank");
                let flags = bucket.offset(layout::GROUP_FLAGS);
                let shift = universe_id_map_bucket::proposed::FLAGS_FIRST_BIT + 4 * index;
                flags.store_plain(flags.load_plain::<u32>() & !(15 << shift));
            }
        }
        let live = map_read::field(map, layout::LIVE);
        map_read::set_field(map, layout::LIVE, live.wrapping_sub(used));
        STATE.again_evicted.set(used);
        STATE.stage.set(CText::of(c"again_evicted"));
    }
    for b in 1..BLOCK_COUNT {
        bank(b).store_plain(Address::new(0));
    }
    for slot in head..=BLOCK_LAST {
        let (bucket, index) = map_read::bucket(map, slot).expect("the validated first bank");
        let prev = if slot == head { 0 } else { slot - 1 };
        let next = if slot == BLOCK_LAST { 0 } else { slot + 1 };
        bucket.offset(index as usize * 8).store_plain(u64::from(prev) | (u64::from(next) << 32));
        let generation = bucket.offset(layout::GROUP_GENERATIONS + (index >> 1) as usize * 4);
        generation.store_plain(generation.load_plain::<u32>() & !(0xffff << ((index & 1) * 16)));
    }
    map_read::set_field(map, layout::TAIL, BLOCK_LAST);
    map_read::set_field(map, layout::FREE, BLOCK_LAST - head + 1);
    true
}

/// Mask unused entries before counting the occupied slots in a bucket.
#[test]
fn count_only_live_entries() {
    assert_eq!(live_count(0xffff_ffff), 3);
    assert_eq!(live_count(0xeeee_ffff), 0);
    assert_eq!(live_count(0x0101_0000), 2);
}
