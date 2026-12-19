//! Set mode: the agreed head. Under X4's map lock the free list is checked (a fresh run from the head to the end
//! of block 0, then exactly the slots freed so far) and moved to the agreed slot, cut after block 0.
use x4::Address;
use x4::CText;
use x4::data::id_registry;

use super::map_read::{self, next_of, prev_of};
use super::state::STATE;
use super::types::BLOCK_LAST;

/// The link word's high half: the next slot.
const NEXT_MASK: u64 = 0xffff_ffff_0000_0000;
/// The link word's low half: the previous slot.
const PREV_MASK: u64 = 0xffff_ffff;

/// Move the head to `base` (C's rid_apply); false with the stage set: nothing changed.
pub fn apply(map: Address, base: u32) -> bool {
    let at = map_read::field(map, id_registry::proposed::HEAD);
    // A foreign universe that stayed in block 0.
    let past = STATE.again_foreign.get() != 0 && (at == 0 || at > base);
    if STATE.again_on.get() != 0
        && !map.offset(id_registry::proposed::BANKS).load_plain::<Address>().is_null()
        && (!map.offset(id_registry::proposed::SECOND_BANK).load_plain::<Address>().is_null() || past)
        && !super::map_again::rebuild(map, base)
    {
        return false;
    }
    let c = map_read::counts(map);
    let last = BLOCK_LAST;
    STATE.stage.set(CText::of(c"head_past_base"));
    if c.head == 0 || c.head > base {
        return false;
    }
    STATE.stage.set(CText::of(c"block_layout"));
    if map.offset(id_registry::proposed::BANKS).load_plain::<Address>().is_null()
        || !map.offset(id_registry::proposed::SECOND_BANK).load_plain::<Address>().is_null()
    {
        return false;
    }
    STATE.stage.set(CText::of(c"free_count"));
    if c.free < last - c.head + 1 {
        return false;
    }
    let freed = c.free - (last - c.head + 1);
    // The fresh run: every slot unused, generation 0, linked to its neighbours.
    STATE.stage.set(CText::of(c"fresh_run"));
    for slot in c.head..=last {
        let Some(p) = map_read::slot(map, slot) else {
            return false;
        };
        if map_read::slot_used(map, slot) || map_read::slot_generation(map, slot) != 0 {
            return false;
        }
        let v = p.load_plain::<u64>();
        let (prev, next) = (prev_of(v), next_of(v));
        if prev != (if slot == c.head { 0 } else { slot - 1 }) {
            return false;
        }
        let next_wrong = if slot < last {
            next != slot + 1
        } else if freed != 0 {
            next == 0
        } else {
            next != 0
        };
        if next_wrong {
            return false;
        }
    }
    // Behind it: exactly the slots freed so far.
    STATE.stage.set(CText::of(c"freed_run"));
    if if freed != 0 { c.tail == last } else { c.tail != last } {
        return false;
    }
    let mut at = next_of(map_read::slot(map, last).expect("the last slot of block 0").load_plain::<u64>());
    let mut seen = 0u32;
    while at != 0 && seen <= freed {
        let Some(p) = map_read::slot(map, at) else {
            return false;
        };
        if map_read::slot_used(map, at) {
            return false;
        }
        if next_of(p.load_plain::<u64>()) == 0 && at != c.tail {
            return false;
        }
        at = next_of(p.load_plain::<u64>());
        seen += 1;
    }
    if seen != freed {
        return false;
    }
    let first = map_read::slot(map, base).expect("the agreed head's slot");
    let end = map_read::slot(map, last).expect("the last slot of block 0");
    first.store_plain::<u64>(first.load_plain::<u64>() & NEXT_MASK); // no previous slot
    end.store_plain::<u64>(end.load_plain::<u64>() & PREV_MASK); // no next slot
    map_read::set_field(map, id_registry::proposed::HEAD, base);
    map_read::set_field(map, id_registry::proposed::TAIL, last);
    map_read::set_field(map, id_registry::proposed::FREE, last - base + 1);
    STATE.head_before.set(c.head);
    STATE.cut.set(freed);
    STATE.skipped.set(base - c.head);
    STATE.stage.set(CText::of(c"set"));
    true
}
