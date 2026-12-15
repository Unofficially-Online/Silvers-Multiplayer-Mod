//! Native entry points and one copy of the rings used by the step and the UI.
use core::ffi::c_void;
use x4::c::{Opaque, c_char, c_int, c_uint, flag};
use x4::{Address, CText, mem, patch};

use super::types::{self, Body, BodyRow, Child, Contact, Identity, Step};
use super::{contacts, install, lua_export, rows, sites, steps, x4_needs};

/// Search in the gate's normal order and require both ends to be reachable.
pub fn allocate(site: u32, size: u32) -> Address {
    let at = x4::image::p(site);
    let start = at.wrapping_add(5) as isize;
    let p = patch::alloc_near(at, size as usize, |page| {
        let low = (page as isize).wrapping_sub(start);
        let high = (page.wrapping_add(size as usize) as isize).wrapping_sub(start);
        low >= i32::MIN as isize && high <= i32::MAX as isize
    });
    Address::new(p as usize)
}

/// The jump page is owned by the trace and writable only during this copy.
pub fn write_page(page: Address, bytes: &[u8]) {
    mem::own_copy(page.as_c(), bytes);
}

/// Preserve the view module's byte swap and any interposed test implementation.
pub fn change_call(expected: i32, value: i32) -> bool {
    change_bytes(expected.to_le_bytes().as_ptr(), value.to_le_bytes().as_ptr()) != 0
}

x4::c_api! {
    module "diagnostics/traces/physics_trace" prefix x4ptrace;
    functions {
        fn ptrace_rel_to(target: *const c_void) -> i32 = sites::relative(Address::new(target as usize));
        fn ptrace_call_state() -> c_int = sites::call_state();
        fn ptrace_pins_ok() -> c_int = flag(sites::verified());
        fn ptrace_alloc_near(site: c_uint, size: c_uint) -> Address = allocate(site, size);
        fn ptrace_write_stub() -> c_int = flag(sites::write());
        fn ptrace_stub_owned() -> c_int = flag(sites::stub_owned());
        fn ptrace_swap(i: c_uint, expected: Opaque, value: Opaque) -> c_int =
            flag(sites::swap(i, Address::new(expected.value()), Address::new(value.value())));
        fn ptrace_hook(i: c_uint) -> *mut c_void = sites::listener(i).as_c().cast();
        fn ptrace_cas_call(expected: i32, value: i32) -> c_int = flag(change_call(expected, value));
        fn ptrace_arm(ticks: c_uint) -> c_int = flag(install::arm(ticks));
        fn ptrace_children_arm(ticks: c_uint, first: c_uint) -> c_int = flag(install::children(ticks, first));
        fn ptrace_saved_arm() -> c_int = flag(install::saved());
        fn ptrace_from_arm(first: c_uint) -> c_int = flag(install::from_tick(first));
        fn ptrace_owned() -> c_int = flag(sites::owned());
        fn ptrace_check() -> c_int = flag(install::check());
        fn ptrace_restore() = install::restore();
        fn ptrace_fail(why: CText) -> c_int = steps::fail(why);
        fn ptrace_scene_of(system: *const u8) -> c_uint = steps::scene(Address::new(system as usize));
        fn ptrace_begin(system: Address) -> c_int = flag(steps::begin(system));
        fn ptrace_end(result: u32) = steps::end(result);
        fn ptrace_update(system: Opaque, dt: f32, count: c_int, allocator: Opaque, jobs: Opaque) -> u32 =
            steps::update(system, dt, count, allocator, jobs);
        fn ptrace_contact(original: Option<extern "C" fn(Opaque, Opaque, Opaque, Opaque, Opaque)>,
            added: c_uint, this: Opaque, a: Opaque, b: Opaque, manifold: Opaque, settings: Opaque) =
            contacts::record(original.expect("contact listener"), added, [this, a, b, manifold, settings]);
        fn ptrace_added(this: Opaque, a: Opaque, b: Opaque, manifold: Opaque, settings: Opaque) =
            contacts::dispatch(true, [this, a, b, manifold, settings]);
        fn ptrace_persisted(this: Opaque, a: Opaque, b: Opaque, manifold: Opaque, settings: Opaque) =
            contacts::dispatch(false, [this, a, b, manifold, settings]);
        fn ptrace_row(kind: c_uint, index: u64, last: c_int, out: *mut c_char, cap: usize) -> c_int =
            rows::read(kind, index, last != 0, out, cap);
        fn ptrace_status(out: *mut c_char, cap: usize) -> c_int = rows::status(out, cap);
    }
    lua {
        lua_physics_trace = lua_export::arm;
        lua_physics_trace_children = lua_export::children;
        lua_physics_trace_from = lua_export::from;
        lua_physics_trace_saved = lua_export::saved;
        lua_physics_trace_status = lua_export::status;
        lua_physics_trace_row = lua_export::row;
    }
    imports {
        fn swapped() -> c_uint = "ptrace_swapped";
        fn set_swapped(bits: c_uint) = "(void)(ptrace_swapped = bits)";
        fn slot(i: c_uint) -> c_uint = "ptrace_slots[i]";
        fn target(i: c_uint) -> c_uint = "ptrace_targets[i]";
        fn pins() -> usize = "sizeof(ptrace_pins) / sizeof(*ptrace_pins)";
        fn pin_rva(i: usize) -> c_uint = "ptrace_pins[i].rva";
        fn pin_size(i: usize) -> c_uint = "ptrace_pins[i].size";
        fn pin_sha(i: usize) -> CText = "ptrace_pins[i].sha";
        fn update_address() -> Address = "(unsigned char *)(void *)ptrace_update";
        fn added_address() -> Address = "(unsigned char *)(void *)ptrace_added";
        fn persisted_address() -> Address = "(unsigned char *)(void *)ptrace_persisted";
        fn change_bytes(expected: *const u8, value: *const u8) -> c_int =
            "view_cas_bytes(PTRACE_CALL + 1, expected, value, 4)";
        fn boot_mode() -> c_int = "boot_mode";
        fn identities() -> c_int = "world_identity_installed";
        fn reset_step() = "memset(&ptrace_cur, 0, sizeof(ptrace_cur))";
        fn reset_rows() = "(void)(ptrace_step_rows = ptrace_body_rows = ptrace_contact_rows = 0)";
        fn reset_faults() = "(void)(ptrace_failures = ptrace_foreign = ptrace_foreign_steps = 0)";
        fn reset_totals() = "(void)(ptrace_steps = ptrace_native = ptrace_contacts = ptrace_stray = 0)";
        fn reset_children() = "(void)(ptrace_child_rows = 0)";
        fn stub() -> Address = "ptrace_stub";
        fn set_stub(page: Address) = "(void)(ptrace_stub = page)";
        fn has_list() -> c_int = "ptrace_list != NULL";
        fn has_ids() -> c_int = "ptrace_ids != NULL";
        fn has_bodies() -> c_int = "ptrace_body_ring != NULL";
        fn has_contacts() -> c_int = "ptrace_contact_ring != NULL";
        fn set_ids(p: Address) = "(void)(ptrace_ids = (uint32_t *)p)";
        fn keep_ids() = "SESSION_BUFFER(ptrace_ids)";
        fn set_list(p: Address) = "(void)(ptrace_list = (ptrace_body *)p)";
        fn keep_list() = "SESSION_BUFFER(ptrace_list)";
        fn set_steps(p: Address) = "(void)(ptrace_step_ring = (ptrace_step_row *)p)";
        fn keep_steps() = "SESSION_BUFFER(ptrace_step_ring)";
        fn set_bodies(p: Address) = "(void)(ptrace_body_ring = (ptrace_body_row *)p)";
        fn keep_bodies() = "SESSION_BUFFER(ptrace_body_ring)";
        fn set_contacts(p: Address) = "(void)(ptrace_contact_ring = (ptrace_contact_row *)p)";
        fn keep_contacts() = "SESSION_BUFFER(ptrace_contact_ring)";
        fn set_children(p: Address) = "(void)(ptrace_child_ring = (ptrace_child_row *)p)";
        fn keep_children() = "SESSION_BUFFER(ptrace_child_ring)";
        fn set_installed(v: c_int) = "(void)(ptrace_installed = v)";
        fn set_restored(v: c_int) = "(void)(ptrace_restored = v)";
        fn set_saved(v: c_int) = "(void)(ptrace_saved_rows = v)";
        fn set_last(v: c_uint) = "(void)(ptrace_row_ticks = v)";
        fn set_first(v: c_uint) = "(void)(ptrace_row_from = v)";
        fn set_child_ticks(v: c_uint) = "(void)(ptrace_child_ticks = v)";
        fn set_child_from(v: c_uint) = "(void)(ptrace_child_from = v)";
        fn foreign_before() -> i64 = "ptrace_cur.foreign";
        fn set_foreign_before(value: i64) = "(void)(ptrace_cur.foreign = value)";
        fn count() -> c_uint = "ptrace_cur.count";
        fn set_count(value: c_uint) = "(void)(ptrace_cur.count = value)";
        fn in_step() -> c_int = "ptrace_cur.in_step";
        fn set_in_step(value: c_int) = "(void)(ptrace_cur.in_step = value)";
        fn created_read(at: Address, out: *mut u8, n: usize) -> c_int = "created_read(at, out, n)";
        fn mix(value: u64) -> u64 = "lockstep_mix(value)";
        fn scene_rva(i: c_uint) -> c_uint = "ptrace_scenes[i]";
        fn extra_scene(i: c_uint) -> Address = "vsc_extra[i]";
        fn buffer() -> *mut u8 = "ptrace_children_buffer";
        fn body_ids() -> *mut u32 = "ptrace_ids";
        fn body_id(i: c_uint) -> u32 = "ptrace_ids[i]";
        fn load_body(i: c_uint, out: &mut Body) = "(void)(*out = ptrace_list[i])";
        fn store_body(i: c_uint, body: &Body) = "(void)(ptrace_list[i] = *body)";
        fn load_current(out: &mut Step) = "(void)(*out = ptrace_cur.row)";
        fn store_current(row: &Step) = "(void)(ptrace_cur.row = *row)";
        fn set_stage(why: CText) = "(void)(ptrace_stage = why)";
        fn failure() = "(void)InterlockedIncrement64(&ptrace_failures)";
        fn failed() -> i64 = "InterlockedCompareExchange64(&ptrace_failures, 0, 0)";
        fn count_foreign_step() = "(void)InterlockedIncrement64(&ptrace_foreign_steps)";
        fn count_foreign() = "(void)InterlockedIncrement64(&ptrace_foreign)";
        fn foreign_now() -> i64 = "InterlockedCompareExchange64(&ptrace_foreign, 0, 0)";
        fn on_ui() -> c_int = "GetCurrentThreadId() == ui_thread";
        fn active() -> c_int = "stats.active";
        fn phase() -> c_int = "boot_phase";
        fn bump_native() = "(void)++ptrace_native";
        fn bump_steps() = "(void)++ptrace_steps";
        fn bump_stray() = "(void)++ptrace_stray";
        fn bump_contacts() = "(void)++ptrace_contacts";
        fn next_step() -> i64 = "InterlockedIncrement64(&ptrace_step_rows)";
        fn put_step(i: u64, value: &Step) = "(void)(ptrace_step_ring[i] = *value)";
        fn next_body() -> i64 = "InterlockedIncrement64(&ptrace_body_rows)";
        fn put_body(i: u64, value: &BodyRow) = "(void)(ptrace_body_ring[i] = *value)";
        fn next_contact() -> i64 = "InterlockedIncrement64(&ptrace_contact_rows)";
        fn put_contact(i: u64, value: &Contact) = "(void)(ptrace_contact_ring[i] = *value)";
        fn next_child() -> i64 = "InterlockedIncrement64(&ptrace_child_rows)";
        fn put_child(i: u64, value: &Child) = "(void)(ptrace_child_ring[i] = *value)";
        fn accept_ui() -> c_int = "accept_ui()";
        fn done(name: *const c_char, out: *mut c_char, cap: usize, n: c_int) -> c_int =
            "srow_done(name, out, cap, n)";
        fn lookup(runtime: u64) -> u64 = "created_lookup(runtime)";
        fn world_key(runtime: u64, klass: &mut c_uint) -> u64 = "world_identity_key(runtime, klass)";
        fn has_steps() -> c_int = "ptrace_step_ring != NULL";
        fn has_children() -> c_int = "ptrace_child_ring != NULL";
        fn issued() -> u64 = "stats.issued";
        fn stage() -> CText = "ptrace_stage";
        fn step_count() -> i64 = "InterlockedCompareExchange64(&ptrace_step_rows, 0, 0)";
        fn step_at(i: u64, out: &mut Step) = "(void)(*out = ptrace_step_ring[i])";
        fn body_count() -> i64 = "InterlockedCompareExchange64(&ptrace_body_rows, 0, 0)";
        fn body_at(i: u64, out: &mut BodyRow) = "(void)(*out = ptrace_body_ring[i])";
        fn contact_count() -> i64 = "InterlockedCompareExchange64(&ptrace_contact_rows, 0, 0)";
        fn contact_at(i: u64, out: &mut Contact) = "(void)(*out = ptrace_contact_ring[i])";
        fn child_count() -> i64 = "InterlockedCompareExchange64(&ptrace_child_rows, 0, 0)";
        fn child_at(i: u64, out: &mut Child) = "(void)(*out = ptrace_child_ring[i])";
        fn installed() -> c_int = "ptrace_installed";
        fn restored() -> c_int = "ptrace_restored";
        fn saved_rows() -> c_int = "ptrace_saved_rows";
        fn row_ticks() -> c_uint = "ptrace_row_ticks";
        fn child_ticks() -> c_uint = "ptrace_child_ticks";
        fn child_from() -> c_uint = "ptrace_child_from";
        fn row_from() -> c_uint = "ptrace_row_from";
        fn steps() -> u64 = "ptrace_steps";
        fn native() -> u64 = "ptrace_native";
        fn contacts() -> u64 = "ptrace_contacts";
        fn stray() -> u64 = "ptrace_stray";
        fn foreign_steps() -> i64 = "ptrace_foreign_steps";
        fn foreign() -> i64 = "ptrace_foreign";
        fn step_rows() -> i64 = "ptrace_step_rows";
        fn body_rows() -> i64 = "ptrace_body_rows";
        fn contact_rows() -> i64 = "ptrace_contact_rows";
        fn failures() -> i64 = "ptrace_failures";
        fn child_rows() -> i64 = "ptrace_child_rows";
    }
    c_vars {
        call_done: c_int = "ptrace_call_done";
        tick: u64 = "ptrace_tick";
        tick_steps: c_uint = "ptrace_tick_steps";
    }
    constants {
        PTRACE_CALL = x4_needs::CALL;
        PTRACE_SLOTS = sites::SLOTS;
        PTRACE_STUB_SIZE = sites::PAGE;
        PTRACE_STOP_REASON = install::STOP;
        PTRACE_UPDATE = x4_needs::UPDATE;
        PTRACE_ADDED = x4_needs::ADDED;
        PTRACE_PERSISTED = x4_needs::PERSISTED;
        PTRACE_BODIES = types::BODIES;
        PTRACE_CHILDREN = types::CHILDREN;
        PTRACE_POINTS = types::POINTS;
        VSC_EXTRA = types::EXTRA;
        WORLD_KEY_NONE = types::NONE;
        WORLD_KEY_CREATED = types::CREATED;
        PTRACE_ROW_TICKS_MAX = types::ROW_TICKS;
        PTRACE_CHILD_TICKS_MAX = types::CHILD_TICKS;
        PTRACE_WORDS = types::WORDS;
        PTRACE_ROW_STEP = types::STEP;
        PTRACE_ROW_BODY = types::BODY;
        PTRACE_ROW_CONTACT = types::CONTACT;
        PTRACE_ROW_CHILD = types::CHILD;
        PTRACE_STEP_RING = types::STEP_RING;
        PTRACE_BODY_RING = types::BODY_RING;
        PTRACE_CONTACT_RING = types::CONTACT_RING;
        PTRACE_CHILD_RING = types::CHILD_RING;
    }
    layouts {
        type ptrace_body = Body { body: body, id: id, shape: shape, mass: mass, body_id: body_id,
            active: active, children: children, words: words, layer: layer, motion: motion, flags: flags };
        type ptrace_id = Identity { runtime: runtime, key: key, klass: klass, which: which };
        type ptrace_step_row = Step { tick: tick, manager: manager, ids: ids, active: active, flags: flags,
            shape: shape, mass: mass, pre: pre, post: post, cids: cids, cshape: cshape, cmass: cmass,
            cpre: cpre, cpost: cpost, cset: cset, corder: corder, ccset: ccset, size: size, step: step,
            result: result, bodies: bodies, keyed: keyed, created: created, local: local, missing: missing,
            contacts: contacts, ckeyed: ckeyed, ccreated: ccreated, clocal: clocal, cforeign: cforeign,
            flips: flips, sensors: sensors, num: num, scene: scene, det: det };
        type ptrace_body_row = BodyRow { tick: tick, shape: shape, mass: mass, id: id, step: step,
            body_id: body_id, active: active, children: children, pre: pre, post: post, layer: layer,
            scene: scene, motion: motion, flags: flags };
        type ptrace_contact_row = Contact { tick: tick, points: points, id: id, step: step, ord: ord,
            body_id: body_id, sub: sub, base: base, normal: normal, depth: depth, count: count,
            settings: settings, motion: motion, added: added, flip: flip, sensor: sensor };
        type ptrace_child_row = Child { tick: tick, part: part, id: id, step: step, index: index,
            count: count, klass: klass, pose: pose, user: user, scene: scene, type: kind, subtype: subtype,
            readable: readable };
    }
}
