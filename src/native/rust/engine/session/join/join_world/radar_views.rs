//! The radar's view savers (session/join/join_world/radar_views.h): GRAVD (every ship's cached parent in both
//! views of the view cache), GRAVB (the Gravidar's three mapped bounds maps by role, carried and inserted
//! through the map's own operator[]) and VIEWL (an object's live view and player view flags; the admission
//! runs the object's own enter or leave handlers where the joiner's flags differ). Every X4 read goes through
//! the join's reader. Kept C, reached by import: the map insert (tests replace it), the handler call itself,
//! the switch and every counter (the JOIN status row and the Lua side read them by name).
use x4::Address;
use x4::c::*;
use x4::image::{self, IMAGE_SPAN};

use super::c_api::{self, Tables};
use super::radar_capture::{VIEW_SLOTS, grav_worker, view_index};
use super::records::*;

/// The two mapped bounds buffers in the worker, 0x40 bytes each (C's JOIN_GRAVB_MAPS).
pub const GRAVB_MAPS: usize = 0x6e10;
/// The base map in the worker (C's JOIN_GRAVB_BASE).
pub const GRAVB_BASE: usize = 0x6e90;
/// The map's operator[] (C's JOIN_GRAVB_INSERT).
pub const GRAVB_INSERT: u32 = 0x10beb90;
/// The most entries one map may hold (C's JOIN_GRAVB_MAX).
pub const GRAVB_MAX: u64 = 4096;
/// The selector of the buffer the radar reads (C's JOIN_GRAVB_READ) ...
pub const GRAVB_READ: u32 = x4::data::gravidar::global::MAPPED_BOUNDS_READ_SELECTOR.rva;
/// ... and of the one it writes (C's JOIN_GRAVB_WRITE).
pub const GRAVB_WRITE: u32 = x4::data::gravidar::global::MAPPED_BOUNDS_WRITE_SELECTOR.rva;
/// An object's live view and player view flags (C's JOIN_VIEWL_FLAGS).
pub const VIEWL_FLAGS: usize = 0x3c8;
/// The vtable slot of the live view enter handler: +8 leave, +0x18 player view enter, +0x20 leave (C's
/// JOIN_VIEWL_SLOT).
pub const VIEWL_SLOT: usize = 0xbb8;
/// The handler family's base enter handler (C's JOIN_VIEWL_BASE).
pub const VIEWL_BASE: u32 = 0x6d1020;
/// The ship classes' vtables GRAVD keeps the cached parents of.
const SHIP_VTABLES: [u32; 5] = [
    x4::data::ship_small::global::VTABLE.rva,
    x4::data::ship_medium::global::VTABLE.rva,
    x4::data::ship_large::global::VTABLE.rva,
    x4::data::ship_extra_large::global::VTABLE.rva,
    x4::data::ship_extra_small::global::VTABLE.rva,
];
/// A view's block in the view cache.
const VIEW_STRIDE: usize = 0x80;
/// The deepest step a map's in-order successor walks.
const TREE_DEPTH: u32 = 64;

/// Whether a vtable is a ship class's (C's join_is_ship_vt).
pub fn is_ship_vtable(vtable: usize) -> bool {
    SHIP_VTABLES.iter().any(|&rva| vtable == image::address(rva).value())
}

/// GRAVD: every ship's cached parent in both views (NONE without one, UNMAPPED when it has no portable ID),
/// sorted by C's qsort; a table that cannot grow ends the capture unsorted, as C's (C's join_capture_gravd).
pub fn capture_gravd(t: Tables) {
    let reader = c_api::reader();
    let cur = view_index();
    let mut cap = 0u32;
    for i in 0..t.id_count() {
        let (runtime, portable) = t.id(i);
        let object = c_api::object(runtime);
        if object.is_null() || !reader.read::<usize>(object).is_some_and(is_ship_vtable) {
            continue;
        }
        for rel in 0..2u32 {
            let mut r = GravdRecord { portable, parent: 0, rel, flags: 0 };
            let slot = object.offset(VIEW_SLOTS + (cur ^ rel) as usize * VIEW_STRIDE);
            let Some(parent) = reader.read::<Address>(slot) else {
                continue;
            };
            if parent.is_null() {
                r.flags = GRAVD_NONE;
            } else {
                r.parent = match reader.read::<u64>(parent.offset(8)) {
                    Some(id) if id != 0 => c_api::portable_key(id),
                    _ => 0,
                };
                if r.parent == 0 {
                    r.flags = GRAVD_UNMAPPED;
                }
            }
            if !t.push_gravd(&mut cap, &r) {
                return;
            }
        }
    }
    if t.gravd_count() > 1 {
        t.sort_gravd();
    }
}

/// The in-order successor of a node of a map's tree (node +0 parent, +8 left, +0x10 right), the header at the
/// end; NULL on a fault or a walk too deep (C's join_gravb_next).
pub fn gravb_next(head: Address, node: Address) -> Address {
    let reader = c_api::reader();
    let mut node = node;
    if let Some(right) = reader.read::<Address>(node.offset(0x10)).filter(|r| !r.is_null()) {
        // the right subtree's leftmost
        node = right;
        for _ in 0..TREE_DEPTH {
            match reader.read::<Address>(node.offset(8)) {
                Some(left) if !left.is_null() => node = left,
                _ => break,
            }
        }
        return node;
    }
    // up while coming from the right
    for _ in 0..TREE_DEPTH {
        let parent = match reader.read::<Address>(node) {
            Some(p) if !p.is_null() => p,
            _ => return Address::NULL,
        };
        if parent == head || reader.read::<Address>(parent.offset(0x10)) != Some(node) {
            return parent;
        }
        node = parent;
    }
    Address::NULL
}

/// The three maps by role (read buffer, write buffer, base), None when the worker or a selector cannot be
/// read (C's join_gravb_maps).
pub fn gravb_maps() -> Option<[Address; GRAVB_ROLES]> {
    let reader = c_api::reader();
    let w = grav_worker();
    if w.is_null() {
        return None;
    }
    let read = reader.read::<u32>(image::address(GRAVB_READ))?;
    let write = reader.read::<u32>(image::address(GRAVB_WRITE))?;
    if read > 1 || write > 1 {
        return None;
    }
    let buffer = |selector: u32| w.offset(GRAVB_MAPS + 0x40 * selector as usize);
    Some([buffer(read), buffer(write), w.offset(GRAVB_BASE)])
}

/// GRAVB's order: by portable ID, role (C's join_gravb_cmp).
pub fn gravb_order(a: &GravbRecord, b: &GravbRecord) -> i32 {
    (a.portable, a.role).cmp(&(b.portable, b.role)) as i32
}

/// GRAVB: every entry of the three maps in each map's order (entries without a portable ID counted), sorted
/// by C's qsort, one per (portable ID, role) (C's join_capture_gravb).
pub fn capture_gravb(t: Tables) {
    let reader = c_api::reader();
    let mut cap = 0u32;
    c_api::gravb_unmapped.set(0);
    let Some(maps) = gravb_maps() else {
        return;
    };
    for (role, &head) in maps.iter().enumerate() {
        let Some(size) = reader.read::<u64>(head.offset(0x28)) else {
            continue;
        };
        let Some(mut node) = reader.read::<Address>(head.offset(0x20)) else {
            continue;
        };
        if size > GRAVB_MAX {
            continue;
        }
        let mut k = 0u64;
        while k < size && !node.is_null() && node != head {
            let mut r = GravbRecord { portable: 0, role: role as u32, v: [0; 3] };
            let Some(key) = reader.read::<u64>(node.offset(0x20)) else {
                break;
            };
            let mut v = [0u8; 12];
            if !reader.read_into(node.offset(0x28), &mut v) {
                break;
            }
            for (lane, bytes) in r.v.iter_mut().zip(v.chunks_exact(4)) {
                *lane = u32::from_le_bytes(bytes.try_into().unwrap_or_default());
            }
            r.portable = if key != 0 { c_api::portable_key(key) } else { 0 };
            if r.portable == 0 {
                add(&c_api::gravb_unmapped);
            } else if !t.push_gravb(&mut cap, &r) {
                return;
            }
            k += 1;
            node = gravb_next(head, node);
        }
    }
    if t.gravb_count() > 1 {
        t.sort_gravb();
    }
    let gravb = t.gravb_mut();
    let (mut k, mut i) = (0usize, 0usize);
    while i < gravb.len() {
        if k == 0 || gravb_order(&gravb[k - 1], &gravb[i]) != 0 {
            gravb[k] = gravb[i];
            k += 1;
        }
        i += 1;
    }
    t.set_gravb_count(k as u32);
}

/// One more on a C counter.
fn add(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// GRAVB's admission: each session entry inserted into the joiner's map of its role through the map's own
/// operator[] and its x, y, r written where they differ (C's join_admit_gravb).
pub fn admit_gravb(s: Tables, mine: Tables) {
    let reader = c_api::reader();
    c_api::gravb_written.set(0);
    c_api::gravb_equal.set(0);
    c_api::gravb_missing.set(0);
    let gravb = s.gravb();
    if gravb.is_empty() {
        return;
    }
    let Some(maps) = gravb_maps() else {
        c_api::gravb_missing.set(c_api::gravb_missing.get().wrapping_add(gravb.len() as u64));
        return;
    };
    for r in gravb {
        // the package's shape check refuses a role past the maps (C would index past them): counted missing
        let map = maps.get(r.role as usize).copied().unwrap_or(Address::NULL);
        let mut runtime = c_api::runtime_of(mine, r.portable);
        let insert = runtime != 0 && !map.is_null();
        let v = if insert { c_api::gravb_insert(map, &mut runtime) } else { Address::NULL };
        if v.is_null() {
            add(&c_api::gravb_missing);
            continue;
        }
        let want: [u8; 12] = core::array::from_fn(|b| r.v[b / 4].to_le_bytes()[b % 4]);
        let mut own = [0u8; 12];
        if reader.read_into(v, &mut own) && own == want {
            add(&c_api::gravb_equal);
            continue;
        }
        if c_api::poke(v, &want) != 0 {
            add(&c_api::gravb_written);
        } else {
            add(&c_api::gravb_equal);
        }
    }
}

/// The object's vtable when it is of the view handler family (its slot VIEWL_SLOT the base handler), else
/// NULL (C's join_viewl_vtable).
pub fn viewl_vtable(object: Address) -> Address {
    let reader = c_api::reader();
    if object.is_null() {
        return Address::NULL;
    }
    let vt = match reader.read::<Address>(object) {
        Some(vt) if !vt.is_null() => vt,
        _ => return Address::NULL,
    };
    if vt.value() < image::base() as usize || image::rva900_of(vt) >= IMAGE_SPAN as usize {
        return Address::NULL;
    }
    match reader.read::<usize>(vt.offset(VIEWL_SLOT)) {
        Some(handler) if handler == image::address(VIEWL_BASE).value() => vt,
        _ => Address::NULL,
    }
}

/// VIEWL's order: by portable ID (C's join_viewl_cmp).
pub fn viewl_order(a: &ViewlRecord, b: &ViewlRecord) -> i32 {
    a.portable.cmp(&b.portable) as i32
}

/// An object's view flags when both read as 0 or 1.
fn view_flags(object: Address) -> Option<[u8; 2]> {
    let mut f = [0u8; 2];
    if !c_api::reader().read_into(object.offset(VIEWL_FLAGS), &mut f) {
        return None;
    }
    Some(f)
}

/// VIEWL: the view flags of every object of the handler family with either set, sorted by C's qsort; a table
/// that cannot grow ends the capture unsorted, as C's (C's join_capture_viewl).
pub fn capture_viewl(t: Tables) {
    let mut cap = 0u32;
    for i in 0..t.id_count() {
        let (runtime, portable) = t.id(i);
        let object = if portable != 0 { c_api::object(runtime) } else { Address::NULL };
        if viewl_vtable(object).is_null() {
            continue;
        }
        let Some(f) = view_flags(object) else {
            continue;
        };
        if (f[0] | f[1]) == 0 || f[0] > 1 || f[1] > 1 {
            continue;
        }
        let r = ViewlRecord { portable, live: f[0], player: f[1], pad: [0; 6] };
        if !t.push_viewl(&mut cap, &r) {
            return;
        }
    }
    if t.viewl_count() > 1 {
        t.sort_viewl();
    }
}

/// The handler at `slot` of the vtable called with the object and the game time, when it lies in the image
/// (C's join_viewl_call).
fn viewl_call(vt: Address, slot: usize, object: Address, time: f64) {
    if let Some(handler) = c_api::reader().read::<usize>(vt.offset(slot)) {
        let address = Address::new(handler);
        if handler >= image::base() as usize && image::rva900_of(address) < IMAGE_SPAN as usize {
            c_api::view_handler_call(address, object, time);
        }
    }
}

/// One object to the session's flags (`want`), entering before leaving each view (C's join_viewl_apply).
fn viewl_apply(object: Address, vt: Address, want: [u8; 2], time: f64) {
    let Some(have) = view_flags(object) else {
        add(&c_api::viewl_missing);
        return;
    };
    if have[0] > 1 || have[1] > 1 {
        add(&c_api::viewl_other);
        return;
    }
    if have == want {
        add(&c_api::viewl_equal);
        return;
    }
    // the live view: enter +0, leave +8; the player view: enter +0x18, leave +0x20
    for (view, (enter, leave)) in [(0usize, 8usize), (0x18, 0x20)].into_iter().enumerate() {
        if want[view] != have[view] {
            viewl_call(vt, VIEWL_SLOT + if want[view] != 0 { enter } else { leave }, object, time);
            add(if want[view] != 0 { &c_api::viewl_entered } else { &c_api::viewl_left });
        }
    }
}

/// The first session record not below `portable`, by C's binary search (its midpoints, so an unsorted table
/// answers as C's).
fn lower_bound(viewl: &[ViewlRecord], portable: u64) -> usize {
    let (mut lo, mut hi) = (0usize, viewl.len());
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        if viewl[mid].portable < portable {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    lo
}

/// VIEWL's admission (native_gate_join_viewl) at T's game time: the session's objects by portable ID, then
/// the joiner's own flags the session lacks, in its ID table's order (C's join_admit_viewl).
pub fn admit_viewl(s: Tables, mine: Tables) {
    let time = f64::from_bits(s.game());
    c_api::viewl_entered.set(0);
    c_api::viewl_left.set(0);
    c_api::viewl_equal.set(0);
    c_api::viewl_other.set(0);
    c_api::viewl_missing.set(0);
    if c_api::viewl_on.get() == 0 {
        return;
    }
    // the session's objects first: the registrations the handlers make follow their order
    let viewl = s.viewl();
    for r in viewl {
        let object = c_api::object(c_api::runtime_of(mine, r.portable));
        let vt = viewl_vtable(object);
        if vt.is_null() {
            add(&c_api::viewl_missing);
            continue;
        }
        viewl_apply(object, vt, [r.live, r.player], time);
    }
    for i in 0..mine.id_count() {
        let (runtime, portable) = mine.id(i);
        let object = if portable != 0 { c_api::object(runtime) } else { Address::NULL };
        let vt = viewl_vtable(object);
        if vt.is_null() {
            continue;
        }
        match view_flags(object) {
            Some(have) if (have[0] | have[1]) != 0 => {}
            _ => continue,
        }
        let at = lower_bound(viewl, portable);
        if at < viewl.len() && viewl[at].portable == portable {
            continue; // the first pass
        }
        viewl_apply(object, vt, [0, 0], time);
    }
}
