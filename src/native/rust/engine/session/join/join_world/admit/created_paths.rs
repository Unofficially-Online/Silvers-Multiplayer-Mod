//! Restore first-call keys, shield and region parameters, and the path manager's lists.
//! Diagnose created identities outside the package by the largest groups of extra ancestors.
use x4::c::c_int;
use x4::crt::{self, CBlock};
use x4::data::{component, pathing_batch};
use x4::{Address, Row, image};

use super::super::c_api::{self, Scratch, Tables};
use super::super::health_read::{self, ShieldRead, read_in_place};
use super::super::path_capture::{self, PATH_BATCH, PATH_NEXT, PATH_PENDING};
use super::super::records::*;
use super::super::solver_capture::{PARENT, bullet_macro};
use super::super::x4_needs::{PATH_LINK, REGION_VTABLE};
use super::records::{Extra, ExtraGroup, PathNode};
use super::{ROWS, runtime_of, world_row};

/// Identity class created outside the save.
pub const KEY_CREATED: u32 = 1;

/// A fixture key is valid only in its own slot, even if another actor has the same saved ID.
fn fixture(k: KeyRecord) -> Option<c_int> {
    let a = k.actor.wrapping_sub(1);
    if c_api::fixture_configured_c() == 0 || a >= 12 || c_api::fixture_saved_c(a) != k.key {
        return None;
    }
    let known = if k.table == KEYS_NAV_ACTOR {
        let seen = c_api::nav_initialized(a);
        c_api::mark_nav_c(a);
        seen
    } else {
        let seen = c_api::attention_initialized(a);
        c_api::mark_attention_c(a);
        seen
    };
    Some(c_int::from(!known))
}

/// Restore a first call against the joiner's own armed table or fixture.
fn first_call(k: KeyRecord) -> Option<c_int> {
    Some(match k.table {
        KEYS_ATTENTION_ALL if c_api::attention_all_armed_c() != 0 => c_api::attention_first_c(k.key),
        KEYS_NAV_PROBE if c_api::nav_probe_armed_c() != 0 => c_api::probe_first_c(k.key),
        KEYS_NAV_PARAMS if c_api::nav_params_armed_c() != 0 => c_api::params_first_c(k.key),
        KEYS_ATTENTION_ALL | KEYS_NAV_PROBE | KEYS_NAV_PARAMS => -2,
        _ => return fixture(k),
    })
}

/// Apply KEYS before the first admitted frame, sampling bad actors separately from table errors.
pub fn admit_keys(s: Tables) -> c_int {
    let (mut rows, mut actors) = (0, 0);
    for &k in s.keys() {
        let Some(result) = first_call(k) else {
            c_api::keys_actor_c();
            world_row(&mut actors, |row| {
                row.append_text("keys side=session table=")
                    .append_uint(k.table)
                    .append_text(" actor=")
                    .append_uint(k.actor)
                    .append_text(" key=")
                    .append_hex64(k.key)
                    .append_text(" why=actor");
            });
            continue;
        };
        if result < 0 {
            let why = if result == -2 {
                c_api::keys_unarmed_c();
                "unarmed"
            } else {
                c_api::keys_full_c();
                "full"
            };
            world_row(&mut rows, |row| {
                row.append_text("keys side=joiner table=")
                    .append_uint(k.table)
                    .append_text(" key=")
                    .append_hex64(k.key)
                    .append_text(" why=")
                    .append_text(why);
            });
        } else if result == 0 {
            c_api::keys_known_c();
        } else {
            c_api::keys_applied_c(k.table);
        }
    }
    1
}

/// Start a SHIELD diagnostic for the joiner's group.
fn shield_id(row: &mut Row<'_>, key: u64) {
    row.append_text("shield side=joiner id=").append_hex64(key);
}

/// The joiner's shield group of `object` and its parameters, keyed as the session's record; None with a shape row
/// when no group reads or the modifiers' presence differs (flags of an unread group print 0: FOUND-BUGS).
fn shield_match(object: Address, r: &ShieldRecord, rows: &mut u32) -> Option<(Address, ShieldRecord)> {
    let mut group = Address::NULL;
    let (mut value, mut changed, mut maximum, mut count, mut full) = (0, 0, 0, 0, 0);
    let found = ShieldRead {
        group: &mut group,
        value: &mut value,
        changed: &mut changed,
        maximum: &mut maximum,
        count: &mut count,
        full: &mut full,
    };
    let mut now = ShieldRecord::default();
    let read = health_read::shield_read(object, found, None) && !group.is_null();
    if read
        && health_read::shield_params(group, &mut now)
        && now.flags & SHIELD_MODS_PRESENT == r.flags & SHIELD_MODS_PRESENT
    {
        now.portable = r.portable;
        return Some((group, now));
    }
    c_api::count_shield_shape_c();
    world_row(rows, |row| {
        shield_id(row, r.portable);
        row.append_text(" why=shape group=").append_int(i32::from(!group.is_null()));
        row.append_text(" mods=").append_uint(now.flags & SHIELD_MODS_PRESENT);
        row.append_text("/").append_uint(r.flags & SHIELD_MODS_PRESENT);
    });
    None
}

/// Write all three independent fields in C order, leaving modifier factors alone.
fn place_shield(mine: Tables, r: ShieldRecord, rows: &mut u32) -> bool {
    let runtime = runtime_of(mine, r.portable);
    let object = c_api::object(runtime);
    if object.is_null() {
        c_api::shield_missing_c();
        world_row(rows, |row| {
            row.append_text("shield side=session id=")
                .append_hex64(r.portable)
                .append_text(" why=missing runtime=")
                .append_hex_u64(runtime);
        });
        return false;
    }
    let Some((group, now)) = shield_match(object, &r, rows) else {
        return false;
    };
    let wrote = c_api::poke(group.offset(health_read::SHIELD_DELAY), &r.delay.to_le_bytes())
        | c_api::poke(group.offset(health_read::SHIELD_RATE), &r.rate.to_le_bytes())
        | c_api::poke(group.offset(health_read::SHIELD_FACTOR), &r.factor.to_le_bytes());
    if wrote != 0 {
        c_api::shield_fixed_c();
        world_row(rows, |row| {
            shield_id(row, r.portable);
            row.append_text(" why=fixed delay=")
                .append_hex64(now.delay)
                .append_text("/")
                .append_hex64(r.delay)
                .append_text(" rate=")
                .append_hex_digits(now.rate, 8)
                .append_text("/")
                .append_hex_digits(r.rate, 8)
                .append_text(" factor=")
                .append_hex_digits(now.factor, 8)
                .append_text("/")
                .append_hex_digits(r.factor, 8);
        });
    }
    if now.mods != r.mods {
        c_api::shield_mods_c();
        world_row(rows, |row| {
            shield_id(row, r.portable);
            row.append_text(" why=mods mods=");
            for (i, word) in now.mods.into_iter().chain(r.mods).enumerate() {
                if i != 0 {
                    row.append_text(if i == 3 { "/" } else { "," });
                }
                row.append_hex_digits(word, 8);
            }
        });
    }
    true
}

/// Read the live group again after every placement, since another record may share it.
fn still_placed(mine: Tables, r: ShieldRecord) -> bool {
    let object = c_api::object(runtime_of(mine, r.portable));
    let mut group = Address::NULL;
    let mut now = r;
    let fields = ShieldRead {
        group: &mut group,
        value: &mut 0,
        changed: &mut 0,
        maximum: &mut 0,
        count: &mut 0,
        full: &mut 0,
    };
    !object.is_null()
        && health_read::shield_read(object, fields, None)
        && !group.is_null()
        && health_read::shield_params(group, &mut now)
        && now.delay == r.delay
        && now.rate == r.rate
        && now.factor == r.factor
}

/// Apply SHIELD in two passes, checking only the groups placed by the first pass.
pub fn admit_shield(s: Tables, mine: Tables) -> c_int {
    let mut rows = 0;
    let Some(mut placed) = Scratch::<u8>::zeroed(s.shield_count() as usize) else {
        return c_api::fail_memory_c();
    };
    for i in 0..s.shield_count() {
        if place_shield(mine, s.shield(i), &mut rows) {
            placed.put(i as usize, 1);
            c_api::shield_applied_c();
        }
    }
    for i in 0..s.shield_count() {
        if placed.entries()[i as usize] != 0 {
            let r = s.shield(i);
            if !still_placed(mine, r) {
                c_api::shield_conflict_c();
                world_row(&mut rows, |row| {
                    shield_id(row, r.portable);
                    row.append_text(" why=conflict");
                });
            }
        }
    }
    1
}

/// Display an image class relative to the reference build and other values unmodified.
fn class(vtable: usize) -> u64 {
    if vtable >= image::base() as usize {
        image::rva900_of(Address::new(vtable)) as u64
    } else {
        vtable as u64
    }
}

/// A diagnostic outside the per-kind sample limits consumes its slot before formatting.
fn next_row() -> Row<'static> {
    let row = c_api::admission_row();
    c_api::add_row_c();
    row
}

/// Trace a component's parents through the runtime-sorted extra set, with the original cycle limit.
fn ancestors(x: &[Extra], item: Extra) -> (u64, Address) {
    let reader = c_api::reader();
    let mut root = item.runtime;
    let mut p = item.object;
    for _ in 0..64 {
        if p.is_null() {
            break;
        }
        let Some(parent) = reader.read::<Address>(p.offset(PARENT)).filter(|p| !p.is_null()) else {
            return (root, Address::NULL);
        };
        let Some(id) = reader.read::<u64>(parent.offset(component::RUNTIME_ID.offset)) else {
            return (root, Address::NULL);
        };
        if x.binary_search_by_key(&id, |e| e.runtime).is_err() {
            return (root, parent);
        }
        p = parent;
        root = id;
    }
    (root, p)
}

/// Count the first twelve classes in encounter order, combining all further classes.
fn classes(x: &[Extra]) {
    let mut vt = [0usize; 12];
    let mut count = [0u32; 12];
    let (mut nvt, mut other) = (0, 0);
    for e in x {
        let k = vt[..nvt].iter().position(|&v| v == e.vtable).unwrap_or(nvt);
        if k == nvt {
            if nvt == vt.len() {
                other += 1;
                continue;
            }
            vt[k] = e.vtable;
            nvt += 1;
        }
        count[k] += 1;
    }
    let mut text = [0u8; 400];
    let mut row = Row::begin(&mut text);
    row.append_text("created_classes n=").append_uint(x.len() as u32);
    for k in 0..nvt {
        row.append_text(" ").append_hex_u64(class(vt[k])).append_text(":").append_uint(count[k]);
    }
    if other != 0 {
        row.append_text(" other:").append_uint(other);
    }
    if c_api::nrows_c() < ROWS {
        c_api::admission_row().append_chars(&text);
        c_api::add_row_c();
    }
}

/// Read a macro name where available, otherwise use the join's dash.
fn macro_name(object: Address) -> [u8; BULLET_MACRO] {
    let mut name = [0; BULLET_MACRO];
    if object.is_null() || !bullet_macro(object, &mut name) {
        name[0] = b'-';
        name[1] = 0;
    }
    name
}

/// Describe a root and the session object to which it attaches.
fn describe_root(entries: &[Extra], root: u64, groups: u32) {
    let top = entries.iter().rev().find(|e| e.runtime == root).copied().unwrap_or(entries[0]);
    let (mut avt, mut aid, mut akey) = (0usize, 0u64, 0u64);
    if !top.attach.is_null() {
        let reader = c_api::reader();
        read_in_place(reader, top.attach, &mut avt);
        read_in_place(reader, top.attach.offset(component::RUNTIME_ID.offset), &mut aid);
        if aid != 0 {
            akey = c_api::portable_key(aid);
        }
    }
    let mut row = next_row();
    let name = macro_name(top.object);
    let parent = macro_name(top.attach);
    row.append_text("created_root runtime=")
        .append_hex_u64(root)
        .append_text(" id=")
        .append_hex64(top.portable)
        .append_text(" vtable=")
        .append_hex_u64(class(top.vtable))
        .append_text(" macro=")
        .append_chars(&name)
        .append_text(" n=")
        .append_uint(entries.len() as u32)
        .append_text(" groups=")
        .append_uint(groups)
        .append_text(" attach=")
        .append_hex64(akey)
        .append_text(" attach_runtime=")
        .append_hex_u64(aid)
        .append_text(" attach_vtable=")
        .append_hex_u64(class(avt))
        .append_text(" attach_macro=")
        .append_chars(&parent);
}

/// Group the root-sorted objects and report the largest ten groups, breaking ties by root ID.
fn groups(x: &[Extra], g: &mut [ExtraGroup]) {
    let mut n = 0usize;
    for (i, e) in x.iter().enumerate() {
        if n != 0 && g[n - 1].root == e.root {
            g[n - 1].n += 1;
        } else {
            g[n] = ExtraGroup { root: e.root, n: 1, at: i as u32 };
            n += 1;
        }
    }
    crt::sort(&mut g[..n], |a, b| b.n.cmp(&a.n).then(a.root.cmp(&b.root)) as i32);
    for group in g[..n].iter().take(10) {
        if c_api::nrows_c() >= ROWS {
            break;
        }
        let start = group.at as usize;
        describe_root(&x[start..start + group.n as usize], group.root, n as u32);
    }
}

/// Find attachments in runtime order before sorting by root. Failure to allocate drops only the group rows.
pub fn extra_rows(x: &mut [Extra]) {
    for i in 0..x.len() {
        (x[i].root, x[i].attach) = ancestors(x, x[i]);
    }
    classes(x);
    crt::sort(x, |a, b| (a.root, a.runtime).cmp(&(b.root, b.runtime)) as i32);
    if let Some(g) = CBlock::<ExtraGroup>::allocate(x.len()) {
        g.with_mut(|all| groups(x, &mut all[..x.len()]));
        g.free();
    }
}

/// Record missing session keys, with diagnostic allocation failure leaving the counts and first rows intact.
fn find_extras(mine: Tables, keys: &[u64]) {
    let mut extra = Scratch::<Extra>::empty();
    let (mut n, mut cap, mut rows) = (0, 0, 0);
    let mut collecting = true;
    for i in 0..mine.id_count() {
        let m = mine.identity(i);
        if m.klass != KEY_CREATED || keys.binary_search(&m.portable).is_ok() {
            continue;
        }
        let loaded = c_api::unmapped_c(m.runtime);
        let object = c_api::object(m.runtime);
        let mut vtable = 0usize;
        if !object.is_null() {
            read_in_place(c_api::reader(), object, &mut vtable);
        }
        c_api::created_extra_c();
        c_api::extra_loaded_c(loaded);
        if collecting && n == cap {
            cap = if cap == 0 { 256 } else { cap * 2 };
            collecting = extra.grow(cap);
        }
        if collecting {
            let (runtime, portable) = (m.runtime, m.portable);
            let e = Extra { runtime, portable, root: 0, object, attach: Address::NULL, vtable };
            extra.put(n, e);
            n += 1;
        }
        if rows < 3 && c_api::nrows_c() < ROWS {
            rows += 1;
            next_row()
                .append_text("created side=joiner id=")
                .append_hex64(m.portable)
                .append_text(" runtime=")
                .append_hex_u64(m.runtime)
                .append_text(" vtable=")
                .append_hex_u64(class(vtable))
                .append_text(" loaded=")
                .append_int(loaded);
        }
    }
    if n != 0 && collecting {
        let records = extra.prefix(n);
        crt::sort(records, |a, b| a.runtime.cmp(&b.runtime) as i32);
        extra_rows(records);
    }
}

/// Compare local created identities with the sorted keys in the session.
pub fn admit_created(s: Tables, mine: Tables) -> c_int {
    let n = (0..s.id_count()).filter(|&i| s.identity(i).klass == KEY_CREATED).count();
    if n == 0 {
        find_extras(mine, &[]);
        return 1;
    }
    let Some(keys) = CBlock::<u64>::allocate(n) else {
        return c_api::fail_memory_c();
    };
    keys.with_mut(|all| {
        let keys = &mut all[..n];
        let created = (0..s.id_count()).map(|i| s.identity(i)).filter(|r| r.klass == KEY_CREATED);
        for (key, id) in keys.iter_mut().zip(created) {
            *key = id.portable;
        }
        crt::sort(keys, super::u64_order);
        find_extras(mine, keys);
    });
    keys.free();
    1
}

/// Apply the region damage clocks, retaining any partial class read for the shape row.
pub fn admit_region(s: Tables, mine: Tables) -> c_int {
    let mut rows = 0;
    for i in 0..s.region_count() {
        let r = s.region(i);
        let runtime = runtime_of(mine, r.region);
        let object = c_api::object(runtime);
        if object.is_null() {
            c_api::region_missing_c();
            world_row(&mut rows, |row| {
                row.append_text("region side=session id=")
                    .append_hex64(r.region)
                    .append_text(" field=")
                    .append_uint(r.field)
                    .append_text(" why=missing runtime=")
                    .append_hex_u64(runtime);
            });
            continue;
        }
        let mut vt = 0usize;
        let mut n = 0;
        let mut field = Address::NULL;
        if read_in_place(c_api::reader(), object, &mut vt)
            && vt == image::address(REGION_VTABLE).value()
            && let Some((begin, count)) = path_capture::region_fields(object)
        {
            n = count;
            if r.field < n {
                field = path_capture::region_damage(begin, r.field);
            }
        }
        if field.is_null() {
            c_api::region_shape_c();
            world_row(&mut rows, |row| {
                row.append_text("region side=joiner id=")
                    .append_hex64(r.region)
                    .append_text(" field=")
                    .append_uint(r.field)
                    .append_text(" why=shape vtable=")
                    .append_hex_u64(class(vt))
                    .append_text(" fields=")
                    .append_uint(n);
            });
            continue;
        }
        let fixed = c_api::poke(field.offset(path_capture::DAMAGE_LAST), &r.last.to_le_bytes())
            | c_api::poke(field.offset(path_capture::DAMAGE_DUE), &r.due.to_le_bytes());
        if fixed != 0 {
            c_api::region_fixed_c();
        }
        c_api::region_applied_c();
    }
    1
}

/// Remove a node from its current ring while the path thread is idle.
fn unlink(node: usize) {
    let at = Address::new(node);
    let prev = at.load_plain::<usize>();
    let next = at.offset(PATH_LINK).load_plain::<usize>();
    Address::new(prev).offset(PATH_LINK).store_plain(next);
    Address::new(next).store_plain(prev);
}

/// Insert just before the sentinel, preserving C's order of link writes.
pub fn append(sentinel: usize, node: usize) {
    let last = Address::new(sentinel).load_plain::<usize>();
    Address::new(node).store_plain(last);
    Address::new(node).offset(PATH_LINK).store_plain(sentinel);
    Address::new(last).offset(PATH_LINK).store_plain(node);
    Address::new(sentinel).store_plain(node);
}

/// Park a joiner-only agent outside both live lists, in the same ring the C tests inspect.
fn park(node: usize) {
    let head = c_api::parked();
    if head.load_plain::<usize>() == 0 {
        head.offset(PATH_LINK).store_plain(head.value());
        head.store_plain(head.value());
    }
    append(head.value(), node);
}

/// Count a malformed path and sample the reason after truncation to the original check buffer.
fn shape(rows: &mut u32, describe: impl FnOnce(&mut Row<'_>)) {
    let mut check = [0u8; 160];
    describe(&mut Row::begin(&mut check));
    c_api::path_shape_c();
    world_row(rows, |row| {
        row.append_text("path side=joiner why=shape check=").append_chars(&check);
    });
}

/// Both links must lead back to the sentinel. The pair is one guarded read.
fn empty_ring(head: usize) -> bool {
    head != 0 && c_api::reader().read::<[usize; 2]>(Address::new(head)) == Some([head; 2])
}

/// Check each empty batch in vector order, preserving the first failure's diagnostic.
fn check_batch(at: usize, v: u32, b: u32, r: &PathRecord, rows: &mut u32) -> Option<()> {
    let mut check = [0; 160];
    let Some(batch) = c_api::path_batch(at, v, b, r, &mut check) else {
        shape(rows, |row| {
            row.append_chars(&check);
        });
        return None;
    };
    let flag = u32::from(batch.flag);
    if flag == r.flags && batch.count == 0 && batch.cursor == batch.sentinel && empty_ring(batch.sentinel) {
        return Some(());
    }
    shape(rows, |row| {
        row.append_text("batch,vector=").append_uint(v);
        row.append_text(",batch=").append_uint(b);
        row.append_text(",flag=").append_uint(flag).append_text("/").append_uint(r.flags);
        row.append_text(",count=").append_u64(batch.count);
    });
    None
}

/// Check both vector sizes before inspecting any batch or mutating a pending list.
fn batches(manager: Address, records: &[PathRecord], rows: &mut u32) -> Option<([usize; 2], [u32; 2])> {
    let mut begin = [0; 2];
    let mut count = [0; 2];
    for v in 0..2 {
        let mut check = [0; 160];
        let Some((start, n)) = c_api::path_vector(manager, v as u32, &records[v], &mut check) else {
            shape(rows, |row| {
                row.append_chars(&check);
            });
            return None;
        };
        if n != records[v].batch {
            shape(rows, |row| {
                row.append_text("batches,vector=").append_uint(v as u32);
                row.append_text(",joiner=").append_uint(n);
                row.append_text(",session=").append_uint(records[v].batch);
            });
            return None;
        }
        begin[v] = start;
        count[v] = n;
    }
    let mut at = 2;
    for v in 0..2 {
        for b in 0..count[v] {
            let address = begin[v].wrapping_add(b as usize * PATH_BATCH);
            check_batch(address, v as u32, b, &records[at], rows)?;
            at += 1;
        }
    }
    Some((begin, count))
}

/// Read the pending count and sentinel separately, then verify both directions of the ring.
fn pending(manager: Address) -> Option<(usize, Scratch<usize>)> {
    let reader = c_api::reader();
    let at = manager.offset(PATH_PENDING);
    let count = reader.read::<u64>(at)?;
    let sentinel = reader.read::<usize>(at.offset(PATH_LINK))?;
    Some((sentinel, c_api::pending_ring(sentinel, count)?))
}

/// Sort pending agents by portable owner and original position. Only keyed agents must be unique.
fn index_pending<'a>(
    ring: &[usize],
    nodes: &'a mut [PathNode],
    rows: &mut u32,
) -> Option<&'a mut [PathNode]> {
    for (i, &node) in ring.iter().enumerate() {
        nodes[i].key = path_capture::owner(node);
        nodes[i].node = node;
        nodes[i].order = i as u32;
    }
    if !nodes.is_empty() {
        crt::sort(nodes, |a, b| (a.key, a.order).cmp(&(b.key, b.order)) as i32);
    }
    let first = nodes.partition_point(|node| node.key == 0);
    let keyed = &mut nodes[first..];
    for pair in keyed.windows(2) {
        if pair[0].key == pair[1].key {
            shape(rows, |row| {
                row.append_text("pending_duplicate,id=").append_hex64(pair[1].key);
            });
            return None;
        }
    }
    Some(keyed)
}

/// Assign session members and new agents to pending nodes before changing any list.
fn plan(records: &[PathRecord], keyed: &mut [PathNode], place: &mut [usize], rows: &mut u32) {
    let mut missing = 0;
    for (r, target) in records.iter().zip(place) {
        if r.kind < PATH_KIND_MEMBER {
            continue;
        }
        if r.flags & PATH_LOCAL != 0 {
            c_api::path_local_c();
            continue;
        }
        let Ok(i) = keyed.binary_search_by_key(&r.portable, |n| n.key) else {
            c_api::path_missing_c();
            world_row(&mut missing, |row| {
                row.append_text("path side=session id=")
                    .append_hex64(r.portable)
                    .append_text(" why=missing kind=")
                    .append_uint(r.kind)
                    .append_text(" at=")
                    .append_uint(r.vector)
                    .append_text("/")
                    .append_uint(r.batch)
                    .append_text("/")
                    .append_uint(r.position);
            });
            continue;
        };
        if keyed[i].used != 0 {
            shape(rows, |row| {
                row.append_text("session_duplicate,id=").append_hex64(r.portable);
            });
            continue;
        }
        keyed[i].used = 1;
        *target = keyed[i].node;
    }
}

/// Mark the used nodes in the original ring order but sample extras in key order.
fn extras(nodes: &[PathNode], used: &mut [u8]) {
    let mut rows = 0;
    for n in nodes {
        used[n.order as usize] = n.used;
        if n.used == 0 {
            c_api::path_extra_c();
            world_row(&mut rows, |row| {
                row.append_text("path side=joiner id=").append_hex64(n.key).append_text(" why=extra");
            });
        }
    }
}

/// A validated joiner's path manager and its two empty batch vectors.
struct Manager {
    /// Path manager object.
    object: Address,
    /// First batch in each vector.
    begin: [usize; 2],
    /// Batch count in each vector.
    count: [u32; 2],
    /// Sentinel of the pending list.
    sentinel: usize,
}

impl Manager {
    /// Move one batch, falling back to its first placed node when the saved cursor is missing.
    fn fill(&self, at: Address, cursor: u32, members: &[usize]) {
        let sentinel = at.offset(pathing_batch::proposed::SENTINEL).load_plain::<usize>();
        let (mut placed, mut resume) = (0u64, 0usize);
        for (p, &node) in members.iter().enumerate() {
            if node != 0 {
                unlink(node);
                append(sentinel, node);
                placed += 1;
                c_api::path_members_c();
                if p == cursor as usize {
                    resume = node;
                }
            }
        }
        at.offset(pathing_batch::proposed::MEMBER_COUNT).store_plain(placed);
        c_api::pending_sub_c(self.object.offset(PATH_PENDING).value(), placed);
        if resume == 0 {
            resume = Address::new(sentinel).offset(PATH_LINK).load_plain();
        }
        at.offset(pathing_batch::RESUME_NODE).store_plain(resume);
    }

    /// Populate batches first, reorder pending agents, park extras and finally publish the next indices.
    fn apply(&self, records: &[PathRecord], place: &[usize], ring: &[usize], used: &[u8]) {
        let mut i = 2;
        let mut member = 2 + self.count[0] as usize + self.count[1] as usize;
        for v in 0..2 {
            for b in 0..self.count[v] {
                let r = records[i];
                let at = Address::new(self.begin[v]).offset(b as usize * PATH_BATCH);
                let end = member + r.value as usize;
                self.fill(at, r.position, &place[member..end]);
                member = end;
                i += 1;
            }
        }
        for &node in &place[member..] {
            if node != 0 {
                unlink(node);
                append(self.sentinel, node);
                c_api::path_pending_c();
            }
        }
        for (&node, &used) in ring.iter().zip(used) {
            if used == 0 {
                unlink(node);
                park(node);
                c_api::pending_sub_c(self.object.offset(PATH_PENDING).value(), 1);
            }
        }
        for (v, r) in records[..2].iter().enumerate() {
            self.object.offset(PATH_NEXT + v * size_of::<u64>()).store_plain(u64::from(r.value));
        }
    }

    /// Plan and check every node before the strict refusal point. Free scratch in allocation order.
    fn restore(&self, s: Tables, strict: bool, mut ring: Scratch<usize>, rows: &mut u32) -> Result<bool, ()> {
        let count = ring.entries().len();
        let mut nodes = Scratch::<PathNode>::zeroed(count);
        let mut place = Scratch::<usize>::zeroed(s.path_count() as usize);
        let mut used = Scratch::<u8>::zeroed(count);
        let result = match (&mut nodes, &mut place, &mut used) {
            (Some(nodes), Some(place), Some(used)) => {
                let nodes = nodes.entries();
                let place = place.entries();
                let used = used.entries();
                if let Some(keyed) = index_pending(ring.entries(), nodes, rows) {
                    let before = c_api::path_shape_count_c();
                    plan(s.path(), keyed, place, rows);
                    extras(nodes, used);
                    if strict && (c_api::path_strict_c() != 0 || c_api::path_shape_count_c() != before) {
                        Ok(false)
                    } else {
                        self.apply(s.path(), place, ring.entries(), used);
                        Ok(true)
                    }
                } else {
                    Ok(false)
                }
            }
            _ => Err(()),
        };
        drop((ring, nodes, place, used));
        result
    }
}

/// Restore PATH before waking the manager. A shape problem records a diagnostic but still returns success.
pub fn admit_path(s: Tables, strict: bool) -> c_int {
    let mut rows = 0;
    let object = path_capture::manager();
    let empty = s.path_count() == 0;
    if empty || object.is_null() {
        shape(&mut rows, |row| {
            row.append_text(if empty { "records" } else { "manager" });
        });
        return 1;
    }
    let Some((begin, count)) = batches(object, s.path(), &mut rows) else {
        return 1;
    };
    let Some((sentinel, ring)) = pending(object) else {
        shape(&mut rows, |row| {
            row.append_ctext(c_api::join_fault());
        });
        return 1;
    };
    let manager = Manager { object, begin, count, sentinel };
    match manager.restore(s, strict, ring, &mut rows) {
        Err(()) => return c_api::fail_memory_c(),
        Ok(false) => return 1,
        Ok(true) => {}
    }
    let mut why = [0u8; 96];
    if c_api::prime(object, &mut why) {
        c_api::path_primed_c();
    } else {
        shape(&mut rows, |row| {
            row.append_text("prime,").append_chars(&why);
        });
    }
    1
}
