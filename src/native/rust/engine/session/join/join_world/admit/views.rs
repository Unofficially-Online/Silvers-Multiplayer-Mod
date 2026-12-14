//! Preserve in-flight views, restore unpublished children and hold navigation stamps through the next tick.
//! Compare the joiner's freshly captured bullets with the session's census for the admission diagnostics.
//! C owns the pointer lists, child scratch arrays, histogram and counters shared with the hook and status row.
use x4::c::{CVar, c_int};
use x4::{Address, CText, Row, image};

use super::super::agent_state::CONTROLLER;
use super::super::c_api::{self as c, Scratch, Tables};
use super::super::health_read::NAV_VTABLE;
use super::super::radar_capture::{VIEW_SLOTS, grav_vector, view_index};
use super::super::records::{BULLET_BYTES, BulletRecord, VIEWF_INFLIGHT, ViewkRecord};
use super::super::solver_capture::{PARENT, capture_bullets};
use super::super::views_weapons::{VIEW_CHILDREN, VIEW_FLAGS};
use super::super::x4_needs::*;

/// Number of distinct view rewrites retained in the histogram.
pub const HIST: u32 = 32;
/// Maximum number of controllers held for the next step.
pub const KS_MAX: u32 = 1024;
/// Maximum number of bullet comparisons written to the crash note.
pub const BULLET_LINES: u32 = 48;
/// Skip the quadratic pairing above this product of the two counts.
const MAX_PAIRS: u64 = 1 << 24;

/// Increment a C-owned counter.
fn add(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// Order the two pointer lists by address for C's qsort.
pub fn pointer_order(a: &usize, b: &usize) -> c_int {
    a.cmp(b) as c_int
}

/// Keep each in-flight object and up to eleven live ancestors, including duplicates.
/// A failed push leaves the partial list unsorted.
pub fn build_keep(s: Tables, mine: Tables) {
    c::viewf_free_c();
    c::viewf_clear_c();
    c::viewf_keep_cap.set(0);
    c::viewf_nkeep.set(0);
    for record in s.viewf() {
        if record.attention[1] & VIEWF_INFLIGHT == 0 {
            continue;
        }
        let mut at = c::object(c::runtime_of(mine, record.portable));
        for _ in 0..12 {
            if at.is_null() {
                break;
            }
            if c::viewf_push_c(at) == 0 {
                return;
            }
            let Some(parent) = c::reader().read::<usize>(at.offset(WATCH_PARENT)) else {
                break;
            };
            at = c::watch_live_c(Address::new(parent));
        }
    }
    if c::viewf_nkeep.get() > 1 {
        c::viewf_sort_c();
    }
}

/// First index whose key is at least the target, using the admission's midpoint and access order.
fn lower_bound(n: u32, mut below: impl FnMut(u32) -> bool) -> u32 {
    let (mut lo, mut hi) = (0, n);
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        if below(mid) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    lo
}

/// Whether this object retains the joiner's view words.
pub fn kept(object: Address) -> bool {
    let i = lower_bound(c::viewf_nkeep.get(), |i| c::viewf_at_c(i) < object);
    i < c::viewf_nkeep.get() && c::viewf_at_c(i) == object
}

/// Count matching rewrites even after the first 32 distinct triples have filled the histogram.
pub fn hist_add(rel: u32, have: u32, want: u32) {
    let n = c::viewf_hist_n.get();
    for i in 0..n {
        if c::hist_rel_c(i) == rel && c::hist_have_c(i) == have && c::hist_want_c(i) == want {
            c::hist_add_c(i);
            return;
        }
    }
    if n < HIST {
        c::hist_set_rel_c(n, rel);
        c::hist_set_have_c(n, have);
        c::hist_set_want_c(n, want);
        c::hist_first_c();
    } else {
        add(&c::viewf_hist_other);
    }
}

/// Emit the rewrite histogram in first-seen order.
pub fn hist_note() {
    let mut out = [0; 4096];
    let mut row = Row::begin(&mut out);
    row.append_text("[X4LAN] NATIVE_GATE JOIN_VIEWF_HIST other=").append_u64(c::viewf_hist_other.get());
    for i in 0..c::viewf_hist_n.get() {
        if row.len() + 64 >= 4096 {
            break;
        }
        row.append_text(" ")
            .append_uint(c::hist_rel_c(i))
            .append_text(":")
            .append_hex(c::hist_have_c(i))
            .append_text(">")
            .append_hex(c::hist_want_c(i))
            .append_text("*")
            .append_u64(c::hist_n_c(i));
    }
    let n = row.append_text("\r\n").finish();
    c::admission_note(&out[..n]);
}

/// Read the vector, the whole child list if present, then the view flags.
fn read_view(block: Address) -> Option<(usize, usize, u32)> {
    let (begin, count) = grav_vector(block.offset(VIEW_CHILDREN))?;
    let n = count as usize;
    if n != 0 && !c::read_view_children(begin, n) {
        return None;
    }
    let flags = c::reader().read::<u32>(block.offset(VIEW_FLAGS))?;
    Some((begin, n, flags))
}

/// Resolve children in order. None means a requested child was absent, otherwise report exact equality.
fn children(s: Tables, mine: Tables, start: u32, count: u32, n: usize) -> Option<bool> {
    let mut equal = n == count as usize;
    for i in 0..count {
        let key = s.view_child(start as usize + i as usize);
        let want = c::object(c::runtime_of(mine, key));
        if want.is_null() || !(0..n).any(|j| c::view_child_at_c(j) == want.value() as u64) {
            return None;
        }
        c::view_want_c(i, want.value());
        if equal && c::view_child_at_c(i as usize) != want.value() as u64 {
            equal = false;
        }
    }
    Some(equal)
}

/// Only after every child resolves, restore the pointers, vector end and flags in that order.
fn apply_view(s: Tables, mine: Tables, r: ViewkRecord, start: u32, cur: u32) {
    let object = c::object(c::runtime_of(mine, r.portable));
    if object.is_null() {
        c::count_viewk_missing_c();
        return;
    }
    if r.flags != 0 {
        c::count_viewk_unmapped_c();
        return;
    }
    let block = object.offset(VIEW_SLOTS + (cur ^ r.rel) as usize * ATTN_VIEW_STRIDE);
    let Some((begin, n, flags)) = read_view(block) else {
        c::count_viewk_missing_c();
        return;
    };
    let Some(equal) = children(s, mine, start, r.count, n) else {
        c::count_viewk_superset_c();
        return;
    };
    if equal && flags == r.vflags {
        c::count_viewk_equal_c();
        return;
    }
    if !equal {
        let word = size_of::<usize>();
        for i in 0..r.count {
            c::view_poke_c(begin.wrapping_add(i as usize * word), i);
        }
        let end = begin.wrapping_add(r.count as usize * word);
        c::poke(block.offset(VIEW_CHILDREN + word), &end.to_ne_bytes());
        c::count_viewk_children_c();
    }
    if flags != r.vflags {
        c::poke(block.offset(VIEW_FLAGS), &r.vflags.to_ne_bytes());
        c::count_viewk_flags_c();
    }
}

/// Restore unpublished views, consuming their child records even when the parent is missing or unmapped.
pub fn admit_viewk(s: Tables, mine: Tables) {
    let cur = view_index();
    let mut next = 0u32;
    for &r in s.viewk() {
        let start = next;
        next = next.wrapping_add(r.count);
        apply_view(s, mine, r, start, cur);
    }
}

/// Whether the first pending record for this key requests publication.
pub fn pending(s: Tables, key: u64) -> bool {
    let list = s.pend();
    let i = lower_bound(list.len() as u32, |i| list[i as usize].portable < key);
    list.get(i as usize).is_some_and(|r| r.portable == key && r.word != 0)
}

/// First specification for the key, or the count if no specification matches.
pub fn first_spec(s: Tables, key: u64) -> u32 {
    let list = s.spec();
    let n = list.len() as u32;
    let i = lower_bound(n, |i| list[i as usize].portable < key);
    if i < n && list[i as usize].portable == key { i } else { n }
}

/// Whether a due specification reaches the child. An unreadable class answer does not stop propagation.
fn reaches(s: Tables, key: u64, up: &[Address], time: f64) -> bool {
    let mut i = first_spec(s, key) as usize;
    while let Some(&r) = s.spec().get(i) {
        if r.portable != key {
            break;
        }
        if r.flags != 0 && time >= f64::from_bits(r.last) + f64::from_bits(r.interval) {
            // Start at the grandparent and include the ancestor supplying this entry.
            if r.klass == KS_ANY || !up.iter().skip(1).any(|&o| c::ks_isa_c(o, r.klass) == 1) {
                return true;
            }
        }
        i += 1;
    }
    false
}

/// Collect the parent chain before querying any runtime IDs or cache specifications.
pub fn under_spec(s: Tables, object: Address, time: f64) -> bool {
    let mut up = [Address::NULL; 24];
    let mut n = 0;
    let mut at = object;
    for slot in &mut up {
        let Some(parent) = c::reader().read::<usize>(at.offset(PARENT)).filter(|&p| p != 0) else {
            break;
        };
        at = Address::new(parent);
        *slot = at;
        n += 1;
    }
    for (k, &ancestor) in up[..n].iter().enumerate() {
        let Some(id) = c::reader().read::<u64>(ancestor.offset(COMPONENT_ID)).filter(|&id| id != 0) else {
            continue;
        };
        let key = c::portable_key(id);
        if key != 0 && reaches(s, key, &up[..=k], time) {
            return true;
        }
    }
    false
}

/// Resolve a navigation controller and verify its vtable before walking the component's parents.
fn controller(object: Address) -> Option<Address> {
    if object.is_null() {
        return None;
    }
    let at = c::reader().read::<usize>(object.offset(CONTROLLER)).filter(|&p| p != 0)?;
    let controller = Address::new(at);
    let vt = c::reader().read::<usize>(controller)?;
    (vt == image::address(NAV_VTABLE).value()).then_some(controller)
}

/// Hold stamps through the next tick for controllers the session will leave alone.
pub fn keep_stamps(s: Tables, mine: Tables) {
    c::ks_n.set(0);
    c::ks_over.set(0);
    c::ks_missing.set(0);
    c::ks_spec.set(0);
    c::ks_pending.set(0);
    c::ks_listed.set(0);
    c::ks_tick_c(0);
    c::ks_reset_seen_c();
    c::ks_reset_kept_c();
    if c::ks_on.get() == 0 || s.version() < 13 {
        return;
    }
    let time = f64::from_bits(s.game());
    let hz = s.stamp_hz();
    let step = time + 1.0 / f64::from(if hz == 0 { 60 } else { hz });
    for i in 0..s.nav_count() {
        let r = s.nav(i);
        if r.relation != 0 {
            continue;
        }
        add(&c::ks_listed);
        if pending(s, r.portable) {
            add(&c::ks_pending);
            continue;
        }
        let object = c::object(c::runtime_of(mine, r.portable));
        let Some(controller) = controller(object) else {
            add(&c::ks_missing);
            continue;
        };
        if under_spec(s, object, step) {
            add(&c::ks_spec);
        } else if c::ks_n.get() >= KS_MAX {
            add(&c::ks_over);
        } else {
            c::ks_append_c(controller);
        }
    }
    if c::ks_n.get() > 1 {
        c::ks_sort_c();
    }
    if c::ks_n.get() != 0 && c::ks_install_c() != 0 {
        c::ks_tick_c(s.stamp_tick().wrapping_add(1) as i64);
    } else {
        c::ks_n.set(0);
    }
}

/// One captured word, without interpreting floating point or pointer bits.
fn word(r: &BulletRecord, at: usize) -> u64 {
    u64::from_le_bytes(r.bullet[at..at + 8].try_into().expect("bullet word"))
}

/// Emit a bounded diagnostic, including up to 40 macro bytes and optional detail.
pub fn bullet_line(lines: &mut u32, side: CText, why: CText, r: &BulletRecord, more: Option<&[u8]>) {
    if *lines >= BULLET_LINES {
        return;
    }
    *lines += 1;
    let id = word(r, COMPONENT_ID);
    let start = word(r, BULLET_START);
    let last = word(r, BULLET_LAST);
    let next = word(r, BULLET_NEXT);
    let view = word(r, BULLET_VIEW);
    let xyz = &r.bullet[BULLET_POSITION..BULLET_POSITION + 12];
    let name: [u8; 40] = core::array::from_fn(|i| r.macro_name[i] as u8);
    let mut out = [0; 640];
    let mut row = Row::begin(&mut out);
    row.append_text("[X4LAN] NATIVE_GATE JOIN_BULLET side=")
        .append_ctext(side)
        .append_text(" why=")
        .append_ctext(why)
        .append_text(" id=")
        .append_hex_u64(id)
        .append_text(" macro=")
        .append_chars(&name)
        .append_text(" start=")
        .append_hex64(start)
        .append_text(" last=")
        .append_hex64(last)
        .append_text(" next=")
        .append_hex64(next)
        .append_text(" zone=")
        .append_hex64(r.zone)
        .append_text(" shooter=")
        .append_hex64(r.shooter)
        .append_text(" slot=")
        .append_uint(r.position)
        .append_text(" flags=")
        .append_hex(r.flags)
        .append_text(" w118=")
        .append_hex64(view)
        .append_text(" at=");
    for (i, lane) in xyz.chunks_exact(4).enumerate() {
        if i != 0 {
            row.append_text(":");
        }
        row.append_hex_digits(u32::from_le_bytes(lane.try_into().expect("position word")), 8);
    }
    if let Some(more) = more {
        row.append_text(" ").append_chars(more);
    }
    let n = row.append_text("\r\n").length();
    if n > 0 {
        c::admission_note(&out[..(n as usize).min(out.len() - 1)]);
    }
}

/// Compare all macro bytes and the exact start bits, optionally requiring the same shooter.
pub fn same(a: &BulletRecord, b: &BulletRecord, shooter: bool) -> bool {
    word(a, BULLET_START) == word(b, BULLET_START)
        && a.macro_name == b.macro_name
        && (!shooter || a.shooter == b.shooter)
}

/// The first unused match, preferring the same shooter before falling back to any shooter.
fn partner(a: &BulletRecord, own: &[BulletRecord], used: &[u8]) -> Option<usize> {
    for shooter in [true, false] {
        if let Some(i) = own.iter().enumerate().position(|(i, b)| used[i] == 0 && same(a, b, shooter)) {
            return Some(i);
        }
    }
    None
}

/// Report flight words first. Ignore the runtime ID and pairs of likely heap pointers.
fn differences(a: &BulletRecord, b: &BulletRecord, text: &mut [u8; 360]) -> bool {
    let mut row = Row::begin(text);
    row.append_text("words=");
    let mut words = 0;
    let heap = (1u64 << 32)..(1u64 << 47);
    for at in (BULLET_FLIGHT..BULLET_BYTES).chain(0..BULLET_FLIGHT).step_by(8) {
        let (x, y) = (word(a, at), word(b, at));
        if x == y || at == COMPONENT_ID || (heap.contains(&x) && heap.contains(&y)) {
            continue;
        }
        words += 1;
        if words <= 8 && row.len() + 48 < 360 {
            if words > 1 {
                row.append_text(",");
            }
            row.append_text("+")
                .append_hex(at as u32)
                .append_text(":")
                .append_hex_u64(x)
                .append_text("/")
                .append_hex_u64(y);
        }
    }
    if a.shooter != b.shooter || a.zone != b.zone {
        words += 1;
        if row.len() + 60 < 360 {
            row.append_text(",owner:").append_hex_u64(b.zone).append_text("/").append_hex_u64(b.shooter);
        }
    }
    words != 0
}

/// Pair records without reusing a joiner entry, then report leftovers in registry order.
fn compare(session: &[BulletRecord], own: &[BulletRecord], used: &mut [u8]) {
    let mut lines = 0;
    for a in session {
        let Some(i) = partner(a, own, used) else {
            add(&c::bul_missing);
            bullet_line(&mut lines, CText::of(c"session"), CText::of(c"missing"), a, None);
            continue;
        };
        used[i] = 1;
        add(&c::bul_paired);
        let mut text = [0; 360];
        if differences(a, &own[i], &mut text) {
            add(&c::bul_apart);
            bullet_line(&mut lines, CText::of(c"both"), CText::of(c"apart"), a, Some(&text));
        }
    }
    for (i, b) in own.iter().enumerate() {
        if used[i] == 0 {
            add(&c::bul_extra);
            bullet_line(&mut lines, CText::of(c"joiner"), CText::of(c"extra"), b, None);
        }
    }
}

/// Capture locally before allocating the match flags and checking the work limit. The census is read-only.
pub fn admit_bullets(s: Tables, own: Tables) {
    c::bul_session.set(u64::from(s.bullet_count()));
    c::bul_apart.set(0);
    c::bul_extra.set(0);
    c::bul_missing.set(0);
    c::bul_paired.set(0);
    c::bul_own.set(0);
    let mut cap = 0;
    capture_bullets(own, &mut cap);
    let n = own.bullet_count();
    c::bul_own.set(u64::from(n));
    if let Some(mut used) = Scratch::<u8>::zeroed(n as usize) {
        if n == 0 || u64::from(s.bullet_count()) * u64::from(n) <= MAX_PAIRS {
            compare(s.bullets(), own.bullets(), used.entries());
        }
    } else {
        c::free_unused_c();
    }
    own.free_bullets();
}
