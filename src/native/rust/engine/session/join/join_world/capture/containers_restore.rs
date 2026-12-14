//! Dock door keys, drone modes, price hundredths, field spawn origins and station bounds.
//! Keep the saved order of removals and writes, including every independent bounds write.

use x4::Address;
use x4::data::component;
use x4::image;

use super::super::x4_needs::*;
use super::records::*;
use super::{Tables, add, c_api, object_at, resolve, source};

/// Test capacity after reading each door key and before reading its right link.
pub fn door_keys(o: Address, cap: usize, mut save: impl FnMut(usize, u64)) -> Option<usize> {
    let reader = c_api::reader();
    let mut node: Address = reader.read(o.offset(DOOR_MAP + DOOR_COUNT))?;
    let mut stack = [Address::NULL; DKEY_MAX];
    let (mut depth, mut n, mut visits) = (0, 0, 0);
    while !node.is_null() || depth != 0 {
        visits += 1;
        if visits > 4 * DKEY_MAX {
            return None;
        }
        if !node.is_null() {
            *stack.get_mut(depth)? = node;
            depth += 1;
            node = reader.read(node.offset(DKEY_LEFT))?;
            continue;
        }
        depth -= 1;
        node = stack[depth];
        let key = reader.read(node.offset(DKEY_KEY))?;
        if n >= cap {
            return None;
        }
        save(n, key);
        n += 1;
        node = reader.read(node.offset(DKEY_RIGHT))?;
    }
    Some(n)
}

/// Materialise a bounded key list for the capture or admission.
fn door_list(o: Address, keys: &mut [u64; DKEY_MAX]) -> Option<usize> {
    door_keys(o, DKEY_MAX, |i, key| keys[i] = key)
}

/// The portable key of a nonzero runtime ID, retaining zero for an unnamed object.
fn key_of(runtime: u64) -> u64 {
    if runtime == 0 { 0 } else { c_api::portable_key(runtime) }
}

/// The unnamed key sorts first in each container's group.
pub fn dkey_order(a: &DkeyRecord, b: &DkeyRecord) -> i32 {
    (a.portable, a.key).cmp(&(b.portable, b.key)) as i32
}

/// Check the map root first, then read it again as the walk begins.
pub fn capture_dkey(t: Tables) {
    let mut cap = 0;
    for i in 0..t.id_count() {
        let o = source(t, i);
        if !c_api::is_container(o) || object_at(o.offset(DOOR_MAP + DOOR_COUNT)).is_none() {
            continue;
        }
        let mut keys = [0; DKEY_MAX];
        let Some(n) = door_list(o, &mut keys) else {
            continue;
        };
        for &runtime in &keys[..n] {
            let r = DkeyRecord { portable: t.id(i).1, key: key_of(runtime) };
            if !t.push_dkey(&mut cap, &r) {
                return;
            }
        }
    }
    t.finish_dkey();
}

/// Delay all removals until every local key is named. Removing an entry rebalances the tree.
fn reconcile_doors(o: Address, group: &[DkeyRecord]) -> Option<()> {
    if group[0].key == 0 || !c_api::is_container(o) {
        return None;
    }
    let mut keys = [0; DKEY_MAX];
    let n = door_list(o, &mut keys)?;
    let mut remove = [0; DKEY_MAX];
    let (mut found, mut count) = (0, 0);
    for &runtime in &keys[..n] {
        let key = key_of(runtime);
        if key == 0 {
            return None;
        }
        if group.iter().any(|r| r.key == key) {
            found += 1;
        } else {
            remove[count] = runtime;
            count += 1;
        }
    }
    for &runtime in &remove[..count] {
        c_api::remove_key(o, runtime);
    }
    if found < group.len() {
        add(&c_api::dkey_lacking);
    }
    if count != 0 {
        add(&c_api::dkey_removed);
    } else {
        add(&c_api::dkey_equal);
    }
    Some(())
}

/// Count a container once for removal or equality and independently for lacking any session key.
pub fn admit_dkey(s: Tables, mine: Tables) {
    for counter in [&c_api::dkey_missing, &c_api::dkey_lacking, &c_api::dkey_equal, &c_api::dkey_removed] {
        counter.set(0);
    }
    if c_api::door_on.get() == 0 {
        return;
    }
    for group in s.dkey().chunk_by(|a, b| a.portable == b.portable) {
        let o = resolve(mine, group[0].portable);
        if reconcile_doors(o, group).is_none() {
            add(&c_api::dkey_missing);
        }
    }
}

/// Drone modes sort by container.
pub fn dron_order(a: &DronRecord, b: &DronRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}

/// Save only valid pending or user modes that a load would replace with the current modes.
pub fn capture_dron(t: Tables) {
    let mut cap = 0;
    for i in 0..t.id_count() {
        let o = source(t, i);
        if !c_api::is_container(o) {
            continue;
        }
        let Some(w) = c_api::reader().read::<[u32; 7]>(o.offset(DRON_MODES)) else {
            continue;
        };
        if w[3..6] == w[..3] && w[6] == w[2] {
            continue;
        }
        if w[3..].iter().any(|&mode| mode >= DRON_LIMIT) {
            continue;
        }
        let r = DronRecord { portable: t.id(i).1, pending: [w[3], w[4], w[5]], user: w[6] };
        if !t.push_dron(&mut cap, &r) {
            return;
        }
    }
    t.finish_dron();
}

/// Write the four pending and user words together, leaving the current modes alone.
pub fn admit_dron(s: Tables, mine: Tables) {
    for counter in [&c_api::dron_missing, &c_api::dron_equal, &c_api::dron_written] {
        counter.set(0);
    }
    if c_api::dron_on.get() == 0 {
        return;
    }
    for r in s.dron() {
        let o = resolve(mine, r.portable);
        let at = o.offset(DRON_PENDING);
        let have = if c_api::is_container(o) { c_api::reader().read::<[u32; 4]>(at) } else { None };
        let [a, b, c] = r.pending;
        let want = [a, b, c, r.user];
        match have {
            None => add(&c_api::dron_missing),
            Some(w) if w == want => add(&c_api::dron_equal),
            Some(_) => {
                at.store_plain(want);
                add(&c_api::dron_written);
            }
        }
    }
}

/// The override or reference list, inline at capacity four and otherwise through its data pointer.
fn prices(o: Address, which: u32) -> Option<(Address, usize)> {
    let v = o.offset(if which != 0 { REFP_REFERENCE } else { REFP_OVERRIDE });
    let reader = c_api::reader();
    let cap: usize = reader.read(v.offset(REFP_CAP))?;
    let n: usize = reader.read(v.offset(REFP_LEN))?;
    if cap < 4 || n > cap || n > REFP_MAX {
        return None;
    }
    let base = if cap == 4 { v } else { object_at(v)? };
    Some((base, n))
}

/// The three separate capture reads, stopping this list on the first failed entry.
fn price_entry(at: Address) -> Option<(Address, i64, i64)> {
    let reader = c_api::reader();
    let ware = reader.read(at)?;
    let buy = reader.read(at.offset(REFP_BUY))?;
    let sell = reader.read(at.offset(REFP_SELL))?;
    Some((ware, buy, sell))
}

/// Prices sort by container, list and ware.
pub fn refp_order(a: &RefpRecord, b: &RefpRecord) -> i32 {
    (a.portable, a.which, a.ware).cmp(&(b.portable, b.which, b.ware)) as i32
}

/// Capture prices with fractional credits, keeping the first record per ware in each list.
pub fn capture_refp(t: Tables) {
    let mut cap = 0;
    for i in 0..t.id_count() {
        let o = source(t, i);
        if !c_api::is_container(o) {
            continue;
        }
        for which in 0..2 {
            let Some((base, n)) = prices(o, which) else {
                continue;
            };
            for j in 0..n {
                let Some((w, buy, sell)) = price_entry(base.offset(REFP_SIZE * j)) else {
                    break;
                };
                if buy % 100 == 0 && sell % 100 == 0 {
                    continue;
                }
                let portable = t.id(i).1;
                let ware = c_api::need_ware(w);
                let r = RefpRecord { portable, ware, buy, sell, which, pad: 0 };
                if ware != 0 && !t.push_refp(&mut cap, &r) {
                    return;
                }
            }
        }
    }
    t.finish_refp();
}

/// Find the first matching ware, skipping unreadable pointers, then read its two prices together.
fn local_price(o: Address, r: &RefpRecord) -> Option<(Address, [i64; 2])> {
    if !c_api::is_container(o) {
        return None;
    }
    let (base, n) = prices(o, r.which)?;
    let reader = c_api::reader();
    for j in 0..n {
        let at = base.offset(REFP_SIZE * j);
        if reader.read(at).is_some_and(|w| c_api::need_ware(w) == r.ware) {
            return Some((at, reader.read(at.offset(REFP_BUY))?));
        }
    }
    None
}

/// Restore hundredths only when both signed prices match the load's truncation toward zero.
pub fn admit_refp(s: Tables, mine: Tables) {
    for counter in [&c_api::refp_missing, &c_api::refp_apart, &c_api::refp_equal, &c_api::refp_written] {
        counter.set(0);
    }
    if c_api::refp_on.get() == 0 {
        return;
    }
    for r in s.refp() {
        let Some((at, have)) = local_price(resolve(mine, r.portable), r) else {
            add(&c_api::refp_missing);
            continue;
        };
        if have == [r.buy, r.sell] {
            add(&c_api::refp_equal);
        } else if have != [r.buy / 100 * 100, r.sell / 100 * 100] {
            add(&c_api::refp_apart);
        } else {
            at.offset(REFP_BUY).store_plain(r.buy);
            at.offset(REFP_SELL).store_plain(r.sell);
            add(&c_api::refp_written);
        }
    }
}

/// Read an object's runtime ID through the join reader.
fn runtime_of(o: Address) -> Option<u64> {
    c_api::reader().read(o.offset(component::RUNTIME_ID.offset)).filter(|&rt| rt != 0)
}

/// The nonzero portable ID of a region or sector.
fn region_key(o: Address) -> Option<u64> {
    let key = c_api::portable_key(runtime_of(o)?);
    (key != 0).then_some(key)
}

/// Compare a class with the test vtable if installed or the running image's vtable.
fn of_class(o: Address, test: usize, rva: u32) -> bool {
    if o.is_null() {
        return false;
    }
    let Some(vt) = c_api::reader().read::<usize>(o) else {
        return false;
    };
    vt == if test != 0 { test } else { image::address(rva).value() }
}

/// A resource area has its own class and registry mode.
fn is_area(o: Address) -> bool {
    of_class(o, c_api::spwn_area_vt.get(), SPWN_AREA_VTABLE)
}

/// Read all four source words together, including the persistent flag which the save already keeps.
fn spawn_source(o: Address) -> Option<(Address, [usize; 4])> {
    if o.is_null() {
        return None;
    }
    let reader = c_api::reader();
    let src = reader.read(o.offset(SPWN_ORIGIN))?;
    if !of_class(src, c_api::spwn_vt.get(), SPWN_VTABLE) {
        return None;
    }
    Some((src, reader.read(src.offset(SPWN_REGION))?))
}

/// A sector's bounded resource-area pointer vector.
fn areas(sector: Address) -> Option<[usize; 2]> {
    if sector.is_null() {
        return None;
    }
    let span = c_api::reader().read::<[usize; 2]>(sector.offset(SPWN_SECTOR_AREAS))?;
    let bytes = span[1].checked_sub(span[0])?;
    (bytes % 8 == 0 && bytes / 8 <= 4096).then_some(span)
}

/// Search for a pointer in a validated span, skipping individual read failures.
fn index_of([begin, end]: [usize; 2], value: usize) -> Option<u32> {
    let reader = c_api::reader();
    let start = Address::new(begin);
    (0..(end - begin) / 8).find(|&i| reader.read(start.offset(8 * i)) == Some(value)).map(|i| i as u32)
}

/// A non-null pointer at the saved place in a validated span.
fn item([begin, end]: [usize; 2], index: u32) -> Option<Address> {
    let i = index as usize;
    if i >= (end - begin) / 8 {
        return None;
    }
    object_at(Address::new(begin).offset(8 * i))
}

/// Resolve each supplied part of a spawn source before publishing any of its indices.
fn spawn_record(t: Tables, i: u32) -> Option<SpwnRecord> {
    let (_, [region, field, area_id, _]) = spawn_source(source(t, i))?;
    if field == 0 && area_id == 0 {
        return None;
    }
    let portable = t.id(i).1;
    let region = Address::new(region);
    let fields = c_api::fobj_fields(region)?;
    let region = region_key(region)?;
    let mut r = SpwnRecord { portable, region, sector: 0, field: 0, area: 0, flags: 0, pad: 0 };
    if field != 0 {
        r.field = index_of(fields, field)?;
        r.flags |= SPWN_FIELD;
    }
    if area_id != 0 {
        let area = c_api::area_lookup(area_id as u64)?;
        if area.is_null() || runtime_of(area)? != area_id as u64 || !is_area(area) {
            return None;
        }
        let sector = c_api::reader().read(area.offset(SPWN_AREA_SECTOR))?;
        let locations = areas(sector)?;
        r.sector = region_key(sector)?;
        r.area = index_of(locations, area.value())?;
        r.flags |= SPWN_AREA;
    }
    Some(r)
}

/// Spawn origins sort by spawned object.
pub fn spwn_order(a: &SpwnRecord, b: &SpwnRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}

/// Stop at the record limit before appending, leaving the partial capture unsorted.
pub fn capture_spwn(t: Tables) {
    let mut cap = 0;
    for i in 0..t.id_count() {
        let Some(r) = spawn_record(t, i) else {
            continue;
        };
        if t.spwn_count() >= SPWN_MAX || !t.push_spwn(&mut cap, &r) {
            return;
        }
    }
    t.finish_spwn();
}

/// Resolve both replacements before comparing the joiner's field pointer and area runtime ID.
fn restore_spawn(s: Tables, mine: Tables, r: &SpwnRecord) -> Option<()> {
    let o = resolve(mine, r.portable);
    let region = c_api::fobj_region(s, mine, r.region);
    let (src, [current, field, area, _]) = spawn_source(o)?;
    if current != region.value() {
        return None;
    }
    let fields = c_api::fobj_fields(region)?;
    let mut want = [0usize; 2];
    if r.flags & SPWN_FIELD != 0 {
        want[0] = item(fields, r.field)?.value();
    }
    if r.flags & SPWN_AREA != 0 {
        let sector = c_api::fobj_region(s, mine, r.sector);
        let location = item(areas(sector)?, r.area)?;
        if !is_area(location) {
            return None;
        }
        want[1] = runtime_of(location)? as usize;
    }
    if [field, area] == want {
        add(&c_api::spwn_equal);
    } else if field != 0 || area != 0 {
        add(&c_api::spwn_apart);
    } else {
        src.offset(SPWN_PAIR).store_plain(want);
        add(&c_api::spwn_written);
    }
    Some(())
}

/// Restore only an empty pair in a source that names the same region.
pub fn admit_spwn(s: Tables, mine: Tables) {
    for counter in [&c_api::spwn_missing, &c_api::spwn_apart, &c_api::spwn_equal, &c_api::spwn_written] {
        counter.set(0);
    }
    if c_api::spwn_on.get() == 0 {
        return;
    }
    for r in s.spwn() {
        if restore_spawn(s, mine, r).is_none() {
            add(&c_api::spwn_missing);
        }
    }
}

/// Identify a station by its bounds getter in the component vtable.
fn is_station(o: Address) -> bool {
    if o.is_null() {
        return false;
    }
    let Some(vt) = object_at(o) else {
        return false;
    };
    c_api::reader().read::<Address>(vt.offset(BNDS_SLOT)) == Some(image::address(BNDS_GETTER))
}

/// Copy the five bounding structs in the original table's order, then the six trailing floats.
pub fn read_bounds(o: Address, out: &mut [u8]) -> bool {
    let reader = c_api::reader();
    let (boxes, tail) = out.split_at_mut(BNDS_STRUCTS * BNDS_BYTES);
    for (k, bytes) in boxes.chunks_exact_mut(BNDS_BYTES).enumerate() {
        if !reader.read_into(o.offset(c_api::bounds_offset(k)), bytes) {
            return false;
        }
    }
    reader.read_into(o.offset(BNDS_TAIL), &mut tail[..4 * BNDS_TAIL_WORDS])
}

/// Bounds sort by station.
pub fn bnds_order(a: &BndsRecord, b: &BndsRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}

/// Save every station's bounds as words, preserving all floating-point bit patterns.
pub fn capture_bnds(t: Tables) {
    let mut cap = 0;
    for i in 0..t.id_count() {
        let o = source(t, i);
        if !is_station(o) {
            continue;
        }
        let mut r = BndsRecord { portable: t.id(i).1, word: [0; BNDS_WORDS], pad: 0 };
        if c_api::read_station(o, &mut r.word) && !t.push_bnds(&mut cap, &r) {
            return;
        }
    }
    t.finish_bnds();
}

/// Try every bounds write even if a previous one changed the station.
pub fn admit_bnds(s: Tables, mine: Tables) {
    for counter in [&c_api::bnds_missing, &c_api::bnds_equal, &c_api::bnds_written] {
        counter.set(0);
    }
    if c_api::bnds_on.get() == 0 {
        return;
    }
    for r in s.bnds() {
        let o = resolve(mine, r.portable);
        if !is_station(o) {
            add(&c_api::bnds_missing);
            continue;
        }
        let (boxes, tail) = c_api::bounds_bytes(&r.word).split_at(BNDS_STRUCTS * BNDS_BYTES);
        let mut changed = 0;
        for (k, bytes) in boxes.chunks_exact(BNDS_BYTES).enumerate() {
            changed |= c_api::poke(o.offset(c_api::bounds_offset(k)), bytes);
        }
        changed |= c_api::poke(o.offset(BNDS_TAIL), &tail[..4 * BNDS_TAIL_WORDS]);
        if changed != 0 {
            add(&c_api::bnds_written);
        } else {
            add(&c_api::bnds_equal);
        }
    }
}
