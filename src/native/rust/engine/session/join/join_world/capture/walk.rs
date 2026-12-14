//! Capture each identity in registry order. Missing objects and unrecognised classes are skipped.
//! The first failed read, allocation or duplicate determines the saver's refusal.

use core::ffi::CStr;

use x4::data::{navigation_agent, navigation_controller, pathing_state};
use x4::{Address, image};

use super::super::admit::attention;
use super::super::agent_state::{self, CONTROLLER, PSLOT_VTABLE};
use super::super::health_read::{self, NAV_VTABLE, ShieldRead};
use super::super::records::*;
use super::super::x4_needs::*;
use super::super::{nav_capture, path_capture, route_capture, solver_capture};
use super::records::BupdRecord;
use super::{Tables, c_api as c, flight_models, object_at, pool};

/// The census class bit for a destructible with hull and body records.
const DESTRUCTIBLE: u32 = 1;
/// The positional class bit for objects with a movement controller.
const MOVABLE: u32 = 2;
/// The Object class bit for an attention timer.
const OBJECT: u32 = 4;
/// The census could not read a verified class bitmap.
const UNKNOWN: u32 = 1 << 31;
/// A null pending transition, distinct from one whose key was lost.
pub const NAV_NULL: u8 = 0;

/// Capacities local to one object walk. Each list grows independently, including the two NAV lists.
#[derive(Default)]
struct Capacities {
    /// Last build updates.
    build: u32,
    /// Levels and optional due times.
    attention: u32,
    /// Hull and current shield values.
    health: u32,
    /// Both possible body slots per destructible.
    body: u32,
    /// Shield group parameters.
    shield: u32,
    /// Region damage field timers.
    region: u32,
    /// Navigation controllers.
    nav: u32,
    /// Additional vectors paired with navigation records.
    tail: u32,
    /// Cached controller transforms.
    pose: u32,
    /// Dock and undock movement.
    dock: u32,
    /// Flight models by Agent.
    flight: u32,
    /// Linear model spline pieces.
    spline: u32,
    /// Pathing Agents.
    agent: u32,
    /// Route heads and their waypoint rows.
    route: u32,
    /// Agent parameter slots.
    param: u32,
    /// Steering models.
    steer: u32,
    /// Steering path points.
    points: u32,
    /// Agent motion solvers.
    solver: u32,
}

impl Capacities {
    /// The same flight lists collect records from both navigation and pilot slot controllers.
    fn flight_lists(&mut self) -> flight_models::Caps<'_> {
        flight_models::Caps {
            flight: &mut self.flight,
            spline: &mut self.spline,
            agent: &mut self.agent,
            route: &mut self.route,
            param: &mut self.param,
            steer: &mut self.steer,
            points: &mut self.points,
            solver: &mut self.solver,
        }
    }
}

/// Cache both true and false build-parent tests. A full cache still tests every new vtable.
pub fn build_class(vtable: usize) -> bool {
    for i in 0..c::seen_count.get() {
        if c::seen_vtable_c(i) == vtable {
            return c::seen_build_c(i) != 0;
        }
    }
    let build = c::build_parent(vtable);
    if c::seen_count.get() < c::seen_limit_c() {
        c::remember_build_c(vtable, i32::from(build));
    }
    build
}

/// A failed JOIN_PUSH terminates the walk at that record.
fn pushed(ok: bool) -> bool {
    ok || c::note_text(c"memory")
}

/// Capture the update time only for a build parent, before sampling attention.
fn build(t: Tables, object: Address, portable: u64, cap: &mut u32) -> bool {
    let Some(last) = c::reader().read::<u64>(object.offset(BUILD_TIME)) else {
        return c::note_object(c"bupd", portable);
    };
    pushed(t.push_bupd(cap, &BupdRecord { portable, last }))
}

/// Every known class has a level. Only an Object has the due time.
fn attention(t: Tables, object: Address, portable: u64, classes: u32, cap: &mut u32) -> bool {
    let Some(level) = c::reader().read::<u32>(object.offset(ATTENTION)) else {
        return c::note_object(c"attention", portable);
    };
    let mut r = AttnRecord { portable, level, due: 0, flags: 0 };
    if classes & OBJECT != 0 {
        let Some(due) = c::reader().read::<u64>(object.offset(ATTENTION_DUE)) else {
            return c::note_object(c"attention", portable);
        };
        r.due = due;
        r.flags |= attention::DUE;
    }
    if c::attn_states_on.get() != 0 && attention::settled(object, level) {
        r.flags |= attention::SETTLED;
    }
    pushed(t.push_attn(cap, &r))
}

/// Sample hull and shield, capture both body slots, then read the shield group's parameters.
fn health(t: Tables, object: Address, portable: u64, now: f64, caps: &mut Capacities) -> bool {
    let Some(hull) = c::reader().read::<u64>(object.offset(HULL)) else {
        return c::note_object(c"hull", portable);
    };
    let mut h = HealthRecord { portable, hull, value: 0, changed: 0, maximum: 0, flags: 0, count: 0 };
    let (mut group, mut full) = (Address::NULL, 0);
    let out = ShieldRead {
        group: &mut group,
        value: &mut h.value,
        changed: &mut h.changed,
        maximum: &mut h.maximum,
        count: &mut h.count,
        full: &mut full,
    };
    if !health_read::shield_read(object, out, Some(now)) {
        return c::note_object(c"shield", portable);
    }
    if !group.is_null() {
        h.flags |= HEALTH_SHIELD;
    }
    if full != 0 {
        h.flags |= HEALTH_FULL;
    }
    if !pushed(t.push_health(&mut caps.health, &h)) || !t.capture_body(object, portable, &mut caps.body) {
        return false;
    }
    if group.is_null() {
        return true;
    }
    let mut r = ShieldRecord { portable, delay: 0, rate: 0, factor: 0, mods: [0; 3], flags: 0 };
    if !health_read::shield_params(group, &mut r) {
        return c::note_object(c"shield_params", portable);
    }
    pushed(t.push_shield(&mut caps.shield, &r))
}

/// Copy the three stored words per aligned vector without converting floating point values.
fn vectors(bank: &[u8], start: usize, xyz: &mut [u32]) {
    for (v, lane) in xyz.chunks_exact_mut(3).enumerate() {
        let at = start + v * BANK_VECTOR_BYTES;
        for (out, bytes) in lane.iter_mut().zip(bank[at..].chunks_exact(4)) {
            *out = u32::from_ne_bytes(bytes.try_into().expect("four bytes"));
        }
    }
}

/// Copy one PBNK role. An unreadable bank or transition discards the entire temporary record.
fn bank(r: &mut PbnkRecord, agent: Address, role: usize, selector: usize) -> Option<()> {
    let at = agent.offset(navigation_agent::STATE_BANKS + selector * NAV_BANK_BYTES);
    let pending = agent.offset(navigation_agent::TRANSITIONS + selector * BANK_PENDING_BYTES);
    let bytes = c::reader().read::<[u8; NAV_BANK_BYTES]>(at)?;
    let [transition, count] = c::reader().read::<[u64; 2]>(pending)?;
    let word = |i: usize| u64::from_ne_bytes(bytes[i..i + 8].try_into().expect("bank word"));
    let b = &mut r.bank[role];
    vectors(&bytes, 0, &mut b.xyz);
    for (k, key) in b.refs.iter_mut().enumerate() {
        let held = word(pathing_state::REFERENCES + 8 * k);
        *key = nav_capture::nav_key(held);
        if held != 0 && *key == 0 {
            r.flags |= 1 << (3 * role + k);
        }
    }
    b.eta = word(pathing_state::APPROACHING_WAYPOINT_TIME);
    let mode = pathing_state::FLIGHT_BEHAVIOUR;
    b.mode = u32::from_ne_bytes(bytes[mode..mode + 4].try_into().expect("mode word"));
    b.arrived = bytes[pathing_state::ARRIVED];
    b.notified = bytes[pathing_state::NOTIFIED.offset];
    b.layer = bytes[pathing_state::MASS_TRAFFIC];
    b.pending_ref = nav_capture::nav_key(transition);
    b.pending_count = count;
    b.pending_state = if transition == 0 {
        NAV_NULL
    } else if b.pending_ref != 0 {
        flight_models::NAV_SAVED
    } else {
        r.flags |= 1 << (3 * role + 2);
        NAV_UNKNOWN
    };
    vectors(&bytes, nav_capture::NAVT_FROM, &mut r.tail[role]);
    Some(())
}

/// Missing selectors, allocation or either read skip PBNK. Only failure to append a complete record is fatal.
fn pilot_banks(t: Tables, controller: Address, portable: u64) -> bool {
    let Some(agent) = object_at(controller.offset(navigation_controller::AGENT)) else {
        return true;
    };
    let Some((read, write)) = route_capture::param_selectors() else {
        return true;
    };
    pushed(c::with_pilot_banks(|r| {
        r.portable = portable;
        bank(r, agent, 0, read as usize).is_none()
            || bank(r, agent, 1, write as usize).is_none()
            || t.push_pbnk(r)
    }))
}

/// NAV replaces the pose. A pilot slot captures its Agent first, then follows the ordinary pose path.
fn controller(t: Tables, object: Address, runtime: u64, portable: u64, caps: &mut Capacities) -> bool {
    let Some(controller) = c::reader().read::<Address>(object.offset(CONTROLLER)) else {
        return c::note_object(c"controller", portable);
    };
    if controller.is_null() {
        return true;
    }
    let mut p = PoseRecord { portable, kind: 0, form: 0, xyz: [0; 12] };
    let form = health_read::pose_form(controller, &mut p.kind);
    if form < 0 {
        return c::note_object(c"controller_vtable", portable);
    }
    if p.kind == NAV_VTABLE {
        let mut nav = NavRecord::ZERO;
        let mut tail = NavtRecord { portable, xyz: [[0; NAVT_VECTORS * 3]; 2] };
        return nav_capture::nav_capture(object, controller, runtime, portable, &mut nav, Some(&mut tail))
            && pushed(t.push_nav(&mut caps.nav, &nav) && t.push_navt(&mut caps.tail, &tail))
            && flight_models::capture_flight(t, controller, runtime, portable, caps.flight_lists())
            && agent_state::capture_agcb(t, controller, portable);
    }
    if p.kind == PSLOT_VTABLE
        && !(flight_models::capture_flight(t, controller, runtime, portable, caps.flight_lists())
            && pilot_banks(t, controller, portable)
            && solver_capture::capture_pcsv(t, controller, portable)
            && agent_state::capture_agcb(t, controller, portable))
    {
        return false;
    }
    if route_capture::dock_kind(p.kind) {
        let mut d = DockRecord { portable, ..DockRecord::ZERO };
        if !route_capture::dock_read(controller, object, p.kind, &mut d) {
            return c::note_object(c"dock", portable);
        }
        return pushed(t.push_dock(&mut caps.dock, &d));
    }
    if form == 0 {
        return true;
    }
    p.form = form as u32;
    if !health_read::pose_lanes(controller, p.form, &mut p.xyz) {
        return c::note_object(c"pose", portable);
    }
    pushed(t.push_pose(&mut caps.pose, &p))
}

/// Visit the region before testing the general class bits. Each successful section leaves its rows in place.
fn visit(t: Tables, runtime: u64, portable: u64, now: f64, caps: &mut Capacities) -> bool {
    let object = c::object(runtime);
    if object.is_null() {
        return true;
    }
    let Some(vtable) = c::reader().read::<usize>(object) else {
        return c::note_object(c"object", portable);
    };
    if vtable == image::address(REGION_VTABLE).value()
        && !path_capture::capture_region(t, object, portable, &mut caps.region)
    {
        return false;
    }
    let classes = c::attn_classes_c(vtable);
    if classes & UNKNOWN != 0 {
        return true;
    }
    if build_class(vtable) && !build(t, object, portable, &mut caps.build) {
        return false;
    }
    if !attention(t, object, portable, classes, &mut caps.attention) {
        return false;
    }
    if classes & DESTRUCTIBLE != 0 && !health(t, object, portable, now, caps) {
        return false;
    }
    classes & MOVABLE == 0 || controller(t, object, runtime, portable, caps)
}

/// Refuse the first adjacent pair with the same portable key in a sorted section.
pub(super) fn distinct<T>(rows: &[T], key: fn(&T) -> u64, reason: &CStr) -> bool {
    for pair in rows.windows(2) {
        let id = key(&pair[1]);
        if id == key(&pair[0]) {
            return c::note_object(reason, id);
        }
    }
    true
}

/// Preserve the order of sorts and duplicate checks, including the partial results on refusal.
fn sort(t: Tables) -> bool {
    t.sort_health();
    if !t.sort_body() {
        return false;
    }
    t.sort_bupd();
    t.sort_navt();
    if !distinct(t.nav_tails(), |r| r.portable, c"navt_duplicate")
        || !distinct(t.builds(), |r| r.portable, c"bupd_duplicate")
    {
        return false;
    }
    t.sort_pose();
    t.sort_shield();
    t.sort_nav();
    t.sort_attn();
    if !distinct(t.health_rows(), |r| r.portable, c"health_duplicate")
        || !distinct(t.poses(), |r| r.portable, c"pose_duplicate")
        || !distinct(t.nav_rows(), |r| r.portable, c"nav_duplicate")
        || !distinct(t.attn(), |r| r.portable, c"attn_duplicate")
    {
        return false;
    }
    t.sort_region();
    for pair in t.regions().windows(2) {
        if path_capture::region_order(&pair[1], &pair[0]) == 0 {
            return c::region_duplicate_c(pair[1].region, pair[1].field) != 0;
        }
    }
    t.sort_flight();
    t.sort_spline();
    if !distinct(t.flight(), |r| r.portable, c"flight_duplicate") {
        return false;
    }
    t.sort_agent();
    t.sort_agcb();
    t.sort_pbnk();
    t.sort_ares();
    t.sort_undk();
    t.sort_agtt();
    t.sort_route();
    t.sort_param();
    t.sort_dock();
    if !distinct(t.dock(), |r| r.portable, c"dock_duplicate") {
        return false;
    }
    t.sort_steer();
    t.sort_steerpt();
    t.sort_solver();
    pool::mark(c"sorts");
    true
}

/// Capture the main thread's sections while the worker pool reads the same identity table.
pub fn objects(t: Tables, now: f64) -> bool {
    c::reset_walk_caps_c();
    c::seen_count.set(0);
    let mut caps = Capacities::default();
    c::reset_probe();
    c::reset_splines_c();
    c::reset_solvers_c();
    let mut i = 0;
    while i < t.id_count() {
        let (runtime, portable) = t.id(i);
        if !visit(t, runtime, portable, now, &mut caps) {
            return false;
        }
        i += 1;
    }
    pool::mark(c"objects");
    sort(t)
}
