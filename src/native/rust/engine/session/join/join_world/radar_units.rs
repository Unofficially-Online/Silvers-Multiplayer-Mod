//! The radar's unit savers (session/join/join_world/radar_units.h): GRAV (one Gravidar unit and the in-order
//! walk of a bucket's tree), the first-Move table's lookup without inserting, GRAVN (the zone groups'
//! neighbour lists, read under the list lock) and GRAVQ (the worker's private command list at T, walked under
//! the ready lock with the worker idle). Every X4 read goes through the join's reader. Kept C, reached by
//! import: the locks (tests replace them), the first-Move table, the GRAV / GRAVN / GRAVQ capacities and
//! every counter.
use x4::Address;
use x4::image::{self, IMAGE_SPAN};

use super::c_api::{self, Tables};
use super::health_read::read_in_place;
use super::radar_capture::{grav_list, gravp_note};
use super::records::*;
use super::shapes_census::{GRAV_ACTIVE_VT, GRAV_PASSIVE_VT, gravn_order};

/// A passive unit's bytes (C's JOIN_GRAV_PASSIVE_BYTES).
pub const GRAV_PASSIVE_BYTES: usize = 0x68;
/// The most tree nodes one bucket's walk visits (C's JOIN_GRAV_NODES).
pub const GRAV_NODES: u32 = 400_000;
/// One zone group of a sector entry (C's JOIN_GRAVN_GROUP).
pub const GRAVN_GROUP: usize = 0x58;
/// The worker's private command list: its sentinel pointer, the size at +8 (C's JOIN_GRAVQ_LIST).
pub const GRAVQ_LIST: usize = 0x69b0;
/// U::GravidarHasScannedEvent's vtable (C's JOIN_GRAVQ_EVENT_VT).
pub const GRAVQ_EVENT_VT: u32 = 0x2baf7d8;
/// U::g_EventCommandQueue: the sentinel pointer, the size at +8 (C's JOIN_GRAVQ_QUEUE).
pub const GRAVQ_QUEUE: u32 = 0x39943a8;
/// The most posts the list may hold (C's JOIN_GRAVQ_MAX).
pub const GRAVQ_MAX: u64 = 65_536;
/// The first-Move table's slots (determinism/scripts/radar/gravidar_deadlines' GDL_TABLE).
pub const GDL_TABLE: usize = 4096;
/// The worker's ready lock (determinism/scripts/radar/gravidar_round_robin's AI_SCHED_W_READY_LOCK) ...
pub const READY_LOCK: usize = 0x6960;
/// ... and its ready byte, 1 when the worker is idle (AI_SCHED_W_READY).
pub const READY: usize = 0x6988;
/// GRAVQ: a post that is not a plain scan event (C's JOIN_GRAVQ_OTHER).
pub const GRAVQ_OTHER: u32 = 2;
/// An empty GRAVQ record.
const GRAVQ_EMPTY: GravqRecord =
    GravqRecord { portable: 0, index: 0, kind: 0, flags: 0, event: 0, time: 0, q: [0; 2] };
/// The deepest tree a bucket's walk follows.
const TREE_DEPTH: usize = 64;
/// The unit's lock (its critical section).
const UNIT_LOCK: usize = 0x18;
/// The unit's two inline contact lists ...
const UNIT_LISTS: [usize; 2] = [0x68, 0x80];
/// ... and the pointers to the other two.
const UNIT_LIST_POINTERS: [usize; 2] = [0x98, 0xa0];
/// The viewer whose player view last took the unit.
const UNIT_VIEWER: usize = 0x10;
/// The worker's GRAVN list lock ...
const GRAVN_LOCK: usize = 0x6890;
/// ... and its sector entries' vector (32 bytes each).
const GRAVN_SECTORS: usize = 0x68b8;
/// One sector entry.
const GRAVN_ENTRY: usize = 32;
/// The most groups or sector entries a vector may hold.
const GRAVN_MAX: u64 = 65_536;
/// A group's neighbour index vector.
const GRAVN_NEIGHBOURS: usize = 0x38;
/// The most neighbours one group's list gives.
const GRAVN_NEIGHBOURS_MAX: u64 = 4096;

/// A little-endian word of a byte block.
fn word(bytes: &[u8], k: usize) -> u64 {
    u64::from_le_bytes(bytes[8 * k..8 * k + 8].try_into().unwrap_or_default())
}

/// The viewer's portable ID at `unit` + 0x10 into the record's bytes (left alone without one).
fn viewer_into(unit: Address, r: &mut GravRecord) {
    if let Some(viewer) = c_api::reader().read::<u64>(unit.offset(UNIT_VIEWER)).filter(|&v| v != 0) {
        let key = c_api::portable_key(viewer);
        r.unit[UNIT_VIEWER..UNIT_VIEWER + 8].copy_from_slice(&key.to_le_bytes());
    }
}

/// One Gravidar unit into GRAV (an active unit's contact lists into GRAVC under its lock). True: go on (what
/// could not be read is counted); false: GRAV cannot grow (C's join_grav_unit).
pub fn grav_unit(t: Tables, unit: Address) -> bool {
    let reader = c_api::reader();
    let read = reader.read::<usize>(unit).and_then(|v| reader.read::<u64>(unit.offset(8)).map(|r| (v, r)));
    let Some((vtable, runtime)) = read else {
        c_api::count_grav_fault();
        return true;
    };
    let active = vtable == image::address(GRAV_ACTIVE_VT).value();
    if !active && vtable != image::address(GRAV_PASSIVE_VT).value() {
        c_api::count_grav_fault();
        return true;
    }
    let mut r = GravRecord { portable: 0, kind: 0, flags: 0, count: [0; GRAV_LISTS], unit: [0; GRAV_BYTES] };
    r.portable = if runtime != 0 { c_api::portable_key(runtime) } else { 0 };
    if r.portable == 0 {
        c_api::count_grav_unmapped();
        return true;
    }
    gravp_note(c_api::object(runtime));
    r.kind = image::rva900_of(Address::new(vtable)) as u32;
    if !active {
        c_api::count_grav_passive();
        if !reader.read_into(unit, &mut r.unit[..GRAV_PASSIVE_BYTES]) {
            c_api::count_grav_fault();
            return true;
        }
        r.unit[..0x40].fill(0);
    } else {
        let before = t.gravc_count();
        r.flags = GRAV_ACTIVE;
        let lock = unit.offset(UNIT_LOCK);
        c_api::grav_lock(lock, true);
        let lists = |r: &mut GravRecord| {
            let Some(second) = reader.read::<usize>(unit.offset(UNIT_LIST_POINTERS[0])) else {
                return false;
            };
            let Some(third) = reader.read::<usize>(unit.offset(UNIT_LIST_POINTERS[1])) else {
                return false;
            };
            grav_list(t, r, 0, unit.offset(UNIT_LISTS[0]))
                && grav_list(t, r, 1, unit.offset(UNIT_LISTS[1]))
                && grav_list(t, r, 2, Address::new(second))
                && grav_list(t, r, 3, Address::new(third))
        };
        let ok = reader.read_into(unit, &mut r.unit) && lists(&mut r);
        c_api::grav_lock(lock, false);
        if !ok {
            // a unit read in part: its contacts dropped, the record flagged; the joiner writes nothing of it
            c_api::count_grav_fault();
            r.flags |= GRAV_UNCARRIED;
            t.set_gravc_count(before);
            r.count = [0; GRAV_LISTS];
        }
        r.unit[..0x40].fill(0);
        r.unit[0x68..0xa8].fill(0);
    }
    // the viewer whose player view last took the unit, as its portable ID: X4 posts
    // ObjectEnteredPlayerViewEvent when it changes
    viewer_into(unit, &mut r);
    if !t.push_grav(&r) {
        c_api::count_grav_fault();
        return false;
    }
    true
}

/// The in-order walk of one bucket's tree, each node's unit into GRAV (as gdig_tree, through the reader).
/// False: a node unreadable, the tree too deep or too large, or GRAV full (C's join_grav_tree).
pub fn grav_tree(t: Tables, head: Address) -> bool {
    let reader = c_api::reader();
    let mut stack = [Address::NULL; TREE_DEPTH];
    let (mut depth, mut count) = (0usize, 0u32);
    let Some(mut node) = reader.read::<Address>(head.offset(8)) else {
        return false;
    };
    while !node.is_null() || depth != 0 {
        while !node.is_null() {
            if depth == TREE_DEPTH {
                return false;
            }
            count += 1;
            if count > GRAV_NODES {
                return false;
            }
            stack[depth] = node;
            depth += 1;
            match reader.read::<Address>(node.offset(8)) {
                Some(left) => node = left,
                None => return false,
            }
        }
        depth -= 1;
        node = stack[depth];
        let Some(unit) = reader.read::<Address>(node.offset(0x28)) else {
            return false;
        };
        if !unit.is_null() && !grav_unit(t, unit) {
            return false;
        }
        match reader.read::<Address>(node.offset(0x10)) {
            Some(right) => node = right,
            None => return false,
        }
    }
    true
}

/// Whether the first-Move table holds `runtime`, without inserting
/// (determinism/scripts/radar/gravidar_deadlines' gdl_first_move table) (C's join_gdl_seen).
pub fn gdl_seen(runtime: u64) -> bool {
    if !c_api::gdl_armed() || runtime == 0 {
        return false;
    }
    let mut h = (x4::lockstep::mix(runtime) as usize) & (GDL_TABLE - 1);
    for _ in 0..GDL_TABLE {
        let seen = c_api::gdl_seen(h);
        if seen == runtime {
            return true;
        }
        if seen == 0 {
            return false;
        }
        h = (h + 1) & (GDL_TABLE - 1);
    }
    false
}

/// A sector entry's sector and its group vector (begin, count) into the caller's values; false: implausible.
/// A failed read may leave the sector partly written, as C's (C's join_gravn_groups).
pub fn gravn_groups(entry: usize, sector: &mut Address, begin: &mut usize, n: &mut u64) -> bool {
    let reader = c_api::reader();
    if !read_in_place(reader, Address::new(entry), sector) || sector.is_null() {
        return false;
    }
    let mut g = [0usize; 2];
    if !read_in_place(reader, Address::new(entry.wrapping_add(8)), &mut g) {
        return false;
    }
    let span = g[1].wrapping_sub(g[0]);
    if g[1] < g[0] || span % GRAVN_GROUP != 0 || (span / GRAVN_GROUP) as u64 > GRAVN_MAX {
        return false;
    }
    *begin = g[0];
    *n = (span / GRAVN_GROUP) as u64;
    true
}

/// A component's portable ID, 0 for none or unreadable (C's join_gravn_key).
pub fn gravn_key(component: Address) -> u64 {
    if component.is_null() {
        return 0;
    }
    match c_api::reader().read::<u64>(component.offset(8)) {
        Some(runtime) if runtime != 0 => c_api::portable_key(runtime),
        _ => 0,
    }
}

/// One sector entry's zone groups into GRAVN (its neighbours, or one NONE record for a group without any).
fn gravn_sector(t: Tables, entry: usize) {
    let reader = c_api::reader();
    let (mut sector, mut begin, mut n) = (Address::NULL, 0usize, 0u64);
    if !gravn_groups(entry, &mut sector, &mut begin, &mut n) {
        c_api::count_grav_fault();
        return;
    }
    let skey = gravn_key(sector);
    if skey == 0 {
        c_api::count_grav_unmapped();
        return;
    }
    let group_at = |i: u64| Address::new(begin.wrapping_add((i as usize).wrapping_mul(GRAVN_GROUP)));
    for i in 0..n {
        let mut group = [0u8; GRAVN_GROUP];
        if !reader.read_into(group_at(i), &mut group) {
            c_api::count_grav_fault();
            continue;
        }
        let zkey = gravn_key(Address::new(word(&group, 0) as usize));
        if zkey == 0 {
            c_api::count_grav_unmapped();
            continue;
        }
        let nb = [word(&group, GRAVN_NEIGHBOURS / 8), word(&group, GRAVN_NEIGHBOURS / 8 + 1)];
        let span = nb[1].wrapping_sub(nb[0]);
        let count = if nb[0] != 0 && nb[1] >= nb[0] && span & 7 == 0 { span / 8 } else { 0 };
        let mut pushed = 0u64;
        let mut k = 0u64;
        while k < count && k < GRAVN_NEIGHBOURS_MAX {
            let index = reader.read::<u64>(Address::new(nb[0].wrapping_add(k.wrapping_mul(8)) as usize));
            let nkey = match index {
                Some(idx) if idx < n => reader.read::<Address>(group_at(idx)).map_or(0, gravn_key),
                _ => 0,
            };
            k += 1;
            if nkey == 0 {
                c_api::count_grav_unmapped();
                continue;
            }
            let r = GravnRecord { sector: skey, zone: zkey, neighbour: nkey, flags: 0, reserved: 0 };
            if !t.push_gravn(&r) {
                c_api::count_grav_fault();
                break;
            }
            pushed += 1;
        }
        if pushed == 0 {
            let r = GravnRecord { sector: skey, zone: zkey, neighbour: 0, flags: GRAVN_NONE, reserved: 0 };
            if !t.push_gravn(&r) {
                c_api::count_grav_fault();
            }
        }
    }
}

/// GRAVN: the sector entries' zone groups and neighbours under the list lock, sorted, one per (sector, zone,
/// neighbour); duplicates (two zones of one key) dropped and counted (C's join_capture_gravn).
pub fn capture_gravn(t: Tables, w: Address) {
    let reader = c_api::reader();
    c_api::gravn_capacity_reset();
    let lock = w.offset(GRAVN_LOCK);
    c_api::grav_lock(lock, true);
    let mut v = [0usize; 2];
    let ok = read_in_place(reader, w.offset(GRAVN_SECTORS), &mut v) && {
        let span = v[1].wrapping_sub(v[0]);
        v[1] >= v[0] && span & 31 == 0 && (span / GRAVN_ENTRY) as u64 <= GRAVN_MAX
    };
    if ok {
        let mut p = v[0];
        while p < v[1] {
            gravn_sector(t, p);
            p = p.wrapping_add(GRAVN_ENTRY);
        }
    } else {
        c_api::count_grav_fault();
    }
    c_api::grav_lock(lock, false);
    if t.gravn_count() != 0 {
        t.sort_gravn();
    }
    let gravn = t.gravn_mut();
    let (mut k, mut i) = (0usize, 0usize);
    while i < gravn.len() {
        if k != 0 && gravn_order(&gravn[k - 1], &gravn[i]) == 0 {
            c_api::count_grav_fault();
        } else {
            gravn[k] = gravn[i];
            k += 1;
        }
        i += 1;
    }
    t.set_gravn_count(k as u32);
}

/// GRAVQ: the worker's private command list at T, walked under the ready lock while the worker is idle (busy
/// counted otherwise); the global event queue's size noted (C's join_capture_gravq).
pub fn capture_gravq(t: Tables, w: Address) {
    let reader = c_api::reader();
    c_api::gravq_capacity_reset();
    c_api::gravq_busy_reset();
    if let Some(global) = reader.read::<u64>(image::address(GRAVQ_QUEUE).offset(8)) {
        c_api::gravq_global_set(global.min(0xffff_ffff) as u32);
    }
    let sentinel = match reader.read::<usize>(w.offset(GRAVQ_LIST)) {
        Some(s) if s != 0 => s,
        _ => return,
    };
    let lock = w.offset(READY_LOCK);
    c_api::gravq_cs(lock, true);
    let start = if c_api::ready_byte(w.offset(READY)) != 1 {
        None
    } else {
        match reader.read::<u64>(w.offset(GRAVQ_LIST + 8)) {
            Some(size) if size <= GRAVQ_MAX => {
                reader.read::<usize>(Address::new(sentinel)).map(|node| (size, node))
            }
            _ => None,
        }
    };
    let Some((size, mut node)) = start else {
        c_api::gravq_busy_add();
        c_api::gravq_cs(lock, false);
        return;
    };
    let base = image::base() as usize;
    let mut i = 0u64;
    while i < size && node != 0 && node != sentinel {
        let mut q = [0u64; 8];
        if !read_in_place(reader, Address::new(node), &mut q) {
            c_api::count_grav_fault();
            break;
        }
        let mut r = GravqRecord { index: i as u32, kind: q[2] as u32, time: q[5], ..GRAVQ_EMPTY };
        if q[3] != 0 {
            r.portable = c_api::portable_key(q[3]);
            if r.portable == 0 {
                r.flags |= GRAVQ_UNMAPPED;
            }
        }
        let mut e = [0u64; 3];
        if q[4] != 0 && read_in_place(reader, Address::new(q[4] as usize), &mut e) {
            let rva = image::rva900_of(Address::new(e[0] as usize));
            if e[0] as usize >= base && rva < IMAGE_SPAN as usize {
                r.event = rva as u32;
            }
        }
        r.q = [e[1], e[2]];
        let plain = r.kind == 3 && q[2] >> 32 == 0 && q[6] == 0 && q[7] == 0 && q[3] != 0;
        if !plain || r.event != GRAVQ_EVENT_VT || e[1] != 0 || e[2] != 0 {
            r.flags |= GRAVQ_OTHER;
        }
        if !t.push_gravq(&r) {
            c_api::count_grav_fault();
            break;
        }
        node = q[0] as usize;
        i += 1;
    }
    c_api::gravq_cs(lock, false);
}
