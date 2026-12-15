//! The physics update boundary, including native fallback on partial samples.
use core::ffi::CStr;

use x4::c::Opaque;
use x4::{Address, CText, image};

use super::types::{BODIES, BODY_RING, Body, BodyRow, CREATED, EXTRA, STEP_RING, Step};
use super::x4_needs::{self as x, system};
use super::{bodies, c_api as c, digests};

/// Original Jolt update signature.
type Update = extern "C" fn(Opaque, f32, i32, Opaque, Opaque) -> u32;

/// Report the first unreadable structure to the next tick check.
pub fn fail(why: CText) -> i32 {
    c::set_stage(why);
    c::failure();
    0
}

/// Main, cutscene and third come first. Slot three is reserved for unknown scenes.
pub fn scene(system: Address) -> u32 {
    for i in 0..3 {
        if x::scene(i).and_then(x::owner) == Some(system) {
            return i;
        }
    }
    for i in 0..EXTRA {
        let extra = c::extra_scene(i);
        if !extra.is_null() && x::owner(extra) == Some(system) {
            return 4 + i;
        }
    }
    3
}

/// Reject stale slot numbers, free-list entries and recycled IDs before reading a body.
fn find(bodies: Address, slots: u64, i: u32) -> Option<Address> {
    let index = c::body_id(i) & x::INDEX_MASK;
    if u64::from(index) >= slots {
        return None;
    }
    let body = x::link(bodies.offset(index as usize * size_of::<Address>()))?;
    if body.value() & x::FREE != 0 || x::read::<u32>(body.offset(x::body::ID))? != c::body_id(i) {
        return None;
    }
    Some(body)
}

/// Count a local body without reading its shape or folding it into the portable sums.
fn inspect(r: &mut Step, b: &mut Body, at: Address) -> Result<(), &'static CStr> {
    b.id = bodies::identity(at);
    if !bodies::state(at, b) {
        return Err(c"body");
    }
    b.body = at;
    r.bodies += 1;
    if b.id.key == 0 {
        r.local += 1;
        return Ok(());
    }
    bodies::geometry(b).ok_or(c"shape")?;
    if c::has_children() != 0 && r.tick <= u64::from(c::child_ticks()) && r.tick >= u64::from(c::child_from())
    {
        bodies::children(r, b);
    }
    digests::before(r, b);
    Ok(())
}

/// Read the full header before validating count. Empty updates require no list pointer.
fn collect(system: Address, r: &mut Step) -> Result<u32, &'static CStr> {
    let count: u64 = x::read(system.offset(system::proposed::ACTIVE_BODIES)).ok_or(c"system")?;
    let list: Address = x::read(system.offset(system::proposed::STEP_LIST)).ok_or(c"system")?;
    let slots: u64 = x::read(system.offset(system::SLOT_COUNT)).ok_or(c"system")?;
    let bodies: Address = x::read(system.offset(system::BODIES)).ok_or(c"system")?;
    if !x::copy(system.offset(system::BODY_COUNT), &mut r.num)
        || !x::copy(system.offset(system::FREE_LIST_HEAD), &mut r.manager)
        || !x::copy(system.offset(system::proposed::DETERMINISTIC_SIMULATION), &mut r.det)
    {
        return Err(c"system");
    }
    if count > u64::from(BODIES) {
        return Err(c"list_capacity");
    }
    if count != 0
        && (list.is_null()
            || bodies.is_null()
            || c::created_read(list, c::body_ids().cast(), count as usize * size_of::<u32>()) == 0)
    {
        return Err(c"list");
    }
    r.size = slots;
    r.manager = digests::manager(r);
    for i in 0..count as u32 {
        let mut b = Body::default();
        let Some(at) = find(bodies, slots, i) else {
            c::store_body(i, &b);
            r.missing += 1;
            continue;
        };
        let result = inspect(r, &mut b, at);
        c::store_body(i, &b);
        result?;
    }
    Ok(count as u32)
}

/// Expose the active step to listeners only after the entire list has been checked.
pub fn begin(system: Address) -> bool {
    let tick = c::issued();
    let step = c::tick_steps.get().wrapping_add(1);
    c::tick_steps.set(step);
    let mut row = Step { tick, step, scene: scene(system) as u8, ..Step::default() };
    let count = match collect(system, &mut row) {
        Ok(count) => count,
        Err(why) => {
            c::store_current(&row);
            fail(CText::of(why));
            return false;
        }
    };
    row.corder = 0xcbf2_9ce4_8422_2325;
    c::store_current(&row);
    c::set_count(count);
    c::set_foreign_before(c::foreign_now());
    c::set_in_step(1);
    true
}

/// Update portable sums before selecting detailed rows.
fn after(r: &mut Step, b: Body, rows: bool) -> bool {
    if b.body.is_null() || b.id.key == 0 {
        return true;
    }
    let mut current = b;
    if !bodies::state(b.body, &mut current) {
        return false;
    }
    let post = digests::state(b.id, current.motion, &current.words, r.scene);
    r.post = r.post.wrapping_add(post);
    let created = u32::from(b.id.klass) == CREATED;
    if created {
        r.cpost = r.cpost.wrapping_add(post);
    }
    if rows && (created || c::saved_rows() != 0) {
        let index = c::next_body().wrapping_sub(1) as u64;
        let row = BodyRow {
            tick: r.tick,
            shape: b.shape,
            mass: b.mass,
            id: b.id,
            step: r.step,
            body_id: b.body_id,
            active: b.active,
            children: b.children,
            pre: b.words,
            post: current.words,
            layer: b.layer,
            scene: r.scene,
            motion: b.motion,
            flags: b.flags,
        };
        c::put_body(index % BODY_RING, &row);
    }
    true
}

/// A failed post-step read leaves earlier body rows but no completed step row.
pub fn end(result: u32) {
    let mut row = Step::default();
    c::load_current(&mut row);
    row.result = result;
    c::store_current(&row);
    c::set_in_step(0);
    let rows = row.tick <= u64::from(c::row_ticks()) && row.tick >= u64::from(c::row_from());
    for i in 0..c::count() {
        let mut b = Body::default();
        c::load_body(i, &mut b);
        if !after(&mut row, b, rows) {
            c::store_current(&row);
            fail(CText::of(c"body_after"));
            return;
        }
    }
    row.cforeign = c::foreign_now().wrapping_sub(c::foreign_before()) as u32;
    c::store_current(&row);
    let index = c::next_step().wrapping_sub(1) as u64;
    c::put_step(index % STEP_RING, &row);
    c::bump_steps();
}

/// All paths call the original exactly once. Foreign steps have their own counter.
pub fn update(system: Opaque, dt: f32, count: i32, allocator: Opaque, jobs: Opaque) -> u32 {
    let original = image::address(x::UPDATE).as_c_fn::<Update>().expect("verified physics update");
    let run = || original(system, dt, count, allocator, jobs);
    if c::installed() == 0 || c::active() == 0 || c::phase() != 3 {
        c::bump_native();
        return run();
    }
    if c::on_ui() == 0 {
        c::count_foreign_step();
        return run();
    }
    if c::tick.get() != c::issued() {
        c::tick.set(c::issued());
        c::tick_steps.set(0);
    }
    if c::failed() != 0 || !begin(Address::new(system.value())) {
        c::set_in_step(0);
        c::bump_native();
        return run();
    }
    let result = run();
    end(result);
    result
}
