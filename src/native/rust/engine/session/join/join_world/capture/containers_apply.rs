//! Capture and restore shared accounts, child order and dock door setup.
//! The join's reader validates the complete door map before the first release or store.

use x4::Address;
use x4::data::component;
use x4::image;

use super::super::x4_needs::*;
use super::records::{AcctRecord, DoorRecord, KidsRecord};
use super::{Tables, add, c_api, object_at, resolve, source};

/// A handle resolves when its slot has an entry, is in use and still has the same generation.
pub fn account_known(handle: u64) -> bool {
    let Some((block, group, slot)) = account_slot(handle) else {
        return false;
    };
    let Some(table) = object_at(image::address(ACCT_TABLE)) else {
        return false;
    };
    if block >= 8 {
        return false;
    }
    let Some(base) = object_at(table.offset(ACCT_BLOCKS + 8 * block)) else {
        return false;
    };
    let at = base.offset(ACCT_GROUP * group);
    let reader = c_api::reader();
    let Some(entry) = reader.read::<Address>(at.offset(8 * slot)) else {
        return false;
    };
    let Some(used) = reader.read::<u32>(at.offset(ACCT_USED)) else {
        return false;
    };
    let Some(gens) = reader.read::<u32>(at.offset(ACCT_GENS + 4 * (slot >> 1))) else {
        return false;
    };
    !entry.is_null() && account_matches(handle, slot, used, gens)
}

/// A container's handle if the account is shared.
fn shared_account(o: Address) -> Option<u64> {
    let reader = c_api::reader();
    let handle = reader.read(o.offset(ACCT_HANDLE))?;
    (reader.read::<u8>(o.offset(ACCT_OWNED))? == 0).then_some(handle)
}

/// ACCT records sort by container.
pub fn acct_order(a: &AcctRecord, b: &AcctRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}

/// Save each container with a non-default shared account once.
pub fn capture_acct(t: Tables) {
    let mut cap = 0;
    for i in 0..t.id_count() {
        let o = source(t, i);
        if !c_api::is_container(o) {
            continue;
        }
        let portable = t.id(i).1;
        let Some(account) = shared_account(o).filter(|&handle| handle >= 2) else {
            continue;
        };
        if !t.push_acct(&mut cap, &AcctRecord { portable, account }) {
            return;
        }
    }
    t.finish_acct();
}

/// Replace a different shared handle only when the joiner's account table recognises it.
pub fn admit_acct(s: Tables, mine: Tables) {
    for counter in [&c_api::acct_unknown, &c_api::acct_missing, &c_api::acct_equal, &c_api::acct_written] {
        counter.set(0);
    }
    if c_api::acct_on.get() == 0 {
        return;
    }
    for r in s.acct() {
        let o = resolve(mine, r.portable);
        let Some(have) = c_api::is_container(o).then(|| shared_account(o)).flatten() else {
            add(&c_api::acct_missing);
            continue;
        };
        if have == r.account {
            add(&c_api::acct_equal);
        } else if !c_api::acct_known(r.account) {
            add(&c_api::acct_unknown);
        } else {
            o.offset(ACCT_HANDLE).store_plain(r.account);
            add(&c_api::acct_written);
        }
    }
}

/// A bounded vector of whole elements. Both endpoints are read before testing the first for null.
fn vector(at: Address, stride: usize, max: usize) -> Option<(Address, usize)> {
    let reader = c_api::reader();
    let begin: Address = reader.read(at)?;
    let end: Address = reader.read(at.offset(VECTOR_END))?;
    let bytes = end.value().checked_sub(begin.value())?;
    let count = bytes / stride;
    (!begin.is_null() && bytes % stride == 0 && count <= max).then_some((begin, count))
}

/// A parent's class buckets in attachment order.
fn buckets(o: Address) -> Option<(Address, usize)> {
    if o.is_null() {
        return None;
    }
    let table = object_at(o.offset(KIDS_TABLE))?;
    vector(table.offset(KIDS_BEGIN), KIDS_BUCKET, KIDS_BUCKETS)
}

/// One bounded, nonempty bucket of at least two children for capture or exactly the group size for admission.
fn children(at: Address, count: usize, out: &mut [Address; KIDS_MAX]) -> bool {
    let mut bytes = [[0u8; 8]; KIDS_MAX];
    if !c_api::reader().read_into(at, bytes[..count].as_flattened_mut()) {
        return false;
    }
    for (dest, word) in out.iter_mut().zip(&bytes[..count]) {
        *dest = Address::new(usize::from_ne_bytes(*word));
    }
    true
}

/// Read distinct portable keys and require that the parent or at least one child belongs to the session.
fn child_keys(parent: u64, kids: &[Address]) -> Option<[u64; KIDS_MAX]> {
    let mut keys = [0; KIDS_MAX];
    let mut ours = parent >> 63 != 0;
    for (i, &child) in kids.iter().enumerate() {
        if child.is_null() {
            return None;
        }
        let runtime = c_api::reader().read::<u64>(child.offset(component::RUNTIME_ID.offset))?;
        if runtime == 0 {
            return None;
        }
        let key = c_api::portable_key(runtime);
        if key == 0 || keys[..i].contains(&key) {
            return None;
        }
        keys[i] = key;
        ours |= key >> 63 != 0;
    }
    ours.then_some(keys)
}

/// KIDS records sort by parent, class bucket and place.
pub fn kids_order(a: &KidsRecord, b: &KidsRecord) -> i32 {
    (a.parent, a.bucket, a.index).cmp(&(b.parent, b.bucket, b.index)) as i32
}

/// Record the order of every eligible bucket. A failed append leaves the partial table unsorted.
pub fn capture_kids(t: Tables) {
    let mut cap = 0;
    for i in 0..t.id_count() {
        let Some((begin, count)) = buckets(source(t, i)) else {
            continue;
        };
        for bucket in 0..count {
            let parent = t.id(i).1;
            let Some((at, n)) = vector(begin.offset(bucket * KIDS_BUCKET), 8, KIDS_MAX) else {
                continue;
            };
            let mut kids = [Address::NULL; KIDS_MAX];
            if n < 2 || !children(at, n, &mut kids) {
                continue;
            }
            let Some(keys) = child_keys(parent, &kids[..n]) else {
                continue;
            };
            for (index, &child) in keys[..n].iter().enumerate() {
                let r = KidsRecord { parent: t.id(i).1, child, bucket: bucket as u32, index: index as u32 };
                if !t.push_kids(&mut cap, &r) {
                    return;
                }
            }
        }
    }
    t.finish_kids();
}

/// Replace only the matching positions in a complete all-children list.
fn reorder_list(list: Address, have: &[Address], want: &[Address]) {
    let Some((begin, count)) = vector(list, 8, KIDS_LIST_MAX) else {
        return;
    };
    let mut positions = [0; KIDS_MAX];
    let mut found = 0;
    for i in 0..count {
        let Some(child) = c_api::reader().read::<Address>(begin.offset(8 * i)) else {
            return;
        };
        if have.contains(&child) {
            if found == have.len() {
                return;
            }
            positions[found] = i;
            found += 1;
        }
    }
    if found == have.len() {
        for (&i, &child) in positions.iter().zip(want) {
            begin.offset(8 * i).store_plain(child);
        }
    }
}

/// Find a matching bucket and read all its children in one call.
fn current_children(o: Address, bucket: usize, have: &mut [Address; KIDS_MAX], n: usize) -> Option<Address> {
    if n > KIDS_MAX {
        return None;
    }
    let (begin, count) = buckets(o)?;
    if bucket >= count {
        return None;
    }
    let (at, len) = vector(begin.offset(bucket * KIDS_BUCKET), 8, KIDS_MAX)?;
    (len == n && children(at, n, have)).then_some(at)
}

/// Resolve a permutation of the current children, rejecting an absent or repeated child.
fn wanted_children(mine: Tables, group: &[KidsRecord], have: &[Address]) -> Option<[Address; KIDS_MAX]> {
    let mut want = [Address::NULL; KIDS_MAX];
    for (i, r) in group.iter().enumerate() {
        let child = resolve(mine, r.child);
        if child.is_null() || !have.contains(&child) || want[..i].contains(&child) {
            return None;
        }
        want[i] = child;
    }
    Some(want)
}

/// Restore the bucket order first and then the two views of all children, counting whole buckets.
pub fn admit_kids(s: Tables, mine: Tables) {
    for counter in [&c_api::kids_missing, &c_api::kids_apart, &c_api::kids_equal, &c_api::kids_written] {
        counter.set(0);
    }
    if c_api::kids_on.get() == 0 {
        return;
    }
    for group in s.kids().chunk_by(|a, b| a.parent == b.parent && a.bucket == b.bucket) {
        let o = resolve(mine, group[0].parent);
        let n = group.len();
        let mut have = [Address::NULL; KIDS_MAX];
        let Some(at) = current_children(o, group[0].bucket as usize, &mut have, n) else {
            add(&c_api::kids_missing);
            continue;
        };
        let have = &have[..n];
        let Some(want) = wanted_children(mine, group, have) else {
            add(&c_api::kids_apart);
            continue;
        };
        let want = &want[..n];
        if have == want {
            add(&c_api::kids_equal);
            continue;
        }
        c_api::children_copy(at, want);
        reorder_list(o.offset(KIDS_LIST_A), have, want);
        reorder_list(o.offset(KIDS_LIST_B), have, want);
        add(&c_api::kids_written);
    }
}

/// Release a door allocation with X4's aligned deallocator.
pub fn free_doors(p: Address, bytes: usize) {
    type Free = extern "C" fn(Address, usize, u32);
    let free = image::address(DOOR_FREE).as_c_fn::<Free>().expect("door deallocator");
    free(p, bytes, DOOR_ALIGNMENT as u32);
}

/// The entry at a given place in a door block.
fn door_entry(block: Address, i: u64) -> Address {
    block.offset(DOOR_ENTRIES + DOOR_ENTRY * i as usize)
}

/// Validate the header and every vector, including the three reads for each unused entry.
fn door_block(block: Address) -> Option<(u64, Address)> {
    if block.is_null() {
        return None;
    }
    let reader = c_api::reader();
    let n = reader.read::<u64>(block).filter(|&n| n <= DOOR_MAX)?;
    let next = reader.read(block.offset(DOOR_NEXT))?;
    for i in 0..n {
        let entry = door_entry(block, i);
        let used: u64 = reader.read(entry)?;
        let data: Address = reader.read(entry.offset(DOOR_DATA))?;
        let cap: u64 = reader.read(entry.offset(DOOR_CAPACITY))?;
        if used != 0 && (!(4..=DOOR_MAX).contains(&cap) || (cap != 4 && data.is_null())) {
            return None;
        }
    }
    Some((n, next))
}

/// Release each used vector that grew beyond its inline storage, rereading the validated entries directly.
fn free_vectors(block: Address, n: u64) {
    for i in 0..n {
        let entry = door_entry(block, i);
        let used = entry.load_plain::<u64>();
        let data = entry.offset(DOOR_DATA).load_plain::<Address>();
        let cap = entry.offset(DOOR_CAPACITY).load_plain::<u64>();
        if used != 0 && cap != 4 {
            c_api::door_free(data, (cap as usize * 8).next_multiple_of(DOOR_ALIGNMENT));
        }
    }
}

/// Relink the first block as a free list and detach all later blocks.
fn reset_first(first: Address, n: u64) {
    free_vectors(first, n);
    for i in 0..n {
        let entry = door_entry(first, i);
        let link = if i + 1 < n { entry.offset(DOOR_ENTRY) } else { Address::NULL };
        entry.store_plain(0u64);
        entry.offset(DOOR_SECOND).store_plain(0u64);
        entry.offset(DOOR_LINK).store_plain(link);
    }
    first.offset(DOOR_NEXT).store_plain(Address::NULL);
}

/// Validate all blocks before any mutation. Retain the first allocation and release the rest in chain order.
fn clear_map(map: Address) -> Option<()> {
    let reader = c_api::reader();
    if reader.read::<u64>(map.offset(DOOR_COUNT))? == 0 {
        return Some(());
    }
    let first = reader.read(map.offset(DOOR_FIRST))?;
    let (n, mut next) = door_block(first)?;
    if n == 0 {
        return None;
    }
    let mut check = next;
    let mut blocks = 0;
    while !check.is_null() {
        blocks += 1;
        if blocks > 64 {
            return None;
        }
        check = door_block(check)?.1;
    }
    reset_first(first, n);
    while !next.is_null() {
        let count = next.load_plain::<u64>();
        let after = next.offset(DOOR_NEXT).load_plain::<Address>();
        free_vectors(next, count);
        let bytes = DOOR_ENTRIES + count as usize * DOOR_ENTRY;
        c_api::door_free(next, bytes.next_multiple_of(DOOR_ALIGNMENT));
        next = after;
    }
    map.offset(DOOR_COUNT).store_plain(0u64);
    map.offset(DOOR_SPACE).store_plain(n);
    map.offset(DOOR_HEAD).store_plain(first.offset(DOOR_ENTRIES));
    map.offset(DOOR_ROOT).store_plain(map);
    map.offset(DOOR_TAIL).store_plain(0u64);
    Some(())
}

/// Read the setup byte and map count of a recognised container.
fn door_state(o: Address) -> Option<(bool, bool)> {
    if !c_api::is_container(o) {
        return None;
    }
    let reader = c_api::reader();
    let ready = reader.read::<u8>(o.offset(DOOR_READY))?;
    let used = reader.read::<u64>(o.offset(DOOR_MAP + DOOR_COUNT))?;
    Some((ready != 0, used != 0))
}

/// DOOR records sort by container.
pub fn door_order(a: &DoorRecord, b: &DoorRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}

/// Save each container whose doors are down or whose door map is empty.
pub fn capture_door(t: Tables) {
    let mut cap = 0;
    for i in 0..t.id_count() {
        let Some((ready, used)) = door_state(source(t, i)) else {
            continue;
        };
        let portable = t.id(i).1;
        let flags = u64::from(!ready) | (u64::from(!used) << 1);
        if flags != 0 && !t.push_door(&mut cap, &DoorRecord { portable, flags }) {
            return;
        }
    }
    t.finish_door();
}

/// Doors down implies an empty map. Clear the setup byte only after the map was cleared successfully.
pub fn admit_door(s: Tables, mine: Tables) {
    for counter in [&c_api::door_missing, &c_api::door_equal, &c_api::door_written] {
        counter.set(0);
    }
    if c_api::door_on.get() == 0 {
        return;
    }
    for r in s.door() {
        let o = resolve(mine, r.portable);
        let down = r.flags & 1 != 0;
        let empty = r.flags & 3 != 0;
        let Some((ready, used)) = door_state(o) else {
            add(&c_api::door_missing);
            continue;
        };
        if !(down && ready || empty && used) {
            add(&c_api::door_equal);
        } else if clear_map(o.offset(DOOR_MAP)).is_none() {
            add(&c_api::door_missing);
        } else {
            if down && ready {
                o.offset(DOOR_READY).store_plain(0u8);
            }
            add(&c_api::door_written);
        }
    }
}
