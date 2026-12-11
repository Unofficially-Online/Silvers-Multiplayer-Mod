//! What the C unit sees of join world while C code still reads it (tools/dev/rust_shell.py): the package's shape
//! checks (session/join/join/package_read.h and the net lane's Rust call them by their C names) and the record
//! orders the captures sort by; the JOIN status row's join world texts (session/join/join/status.h); and what join
//! world takes from its C parts: the steering tables, the capture's timings, the admission's counts.
use x4::c::*;

use super::records::*;
use super::shapes_census::{self, bullet_order, evqt_order, gravd_order, gravn_order, gravp_order};
use super::shapes_flight::{
    self, FLIGHT_BEZIER_AT, FLIGHT_LINEAR, PATH_BATCHES_MAX, PATH_LIST_MAX, STEER_VTABLE,
};
use super::status_write;
use super::steers_carry::{STEER_LIST, STEER_NCLASSES, STEER_NRANGES};

/// A C table of `n` records. C reads a NULL table with records as a fault: so does this (the process ends).
fn table<'a, T>(at: *const T, n: u32) -> &'a [T] {
    assert!(!at.is_null() || n == 0, "join world: a NULL table of {n} records");
    slice(at, n as usize)
}

/// One record behind a qsort / bsearch argument (C reads a NULL one as a fault: so does this).
fn record<'a, T>(at: *const void) -> &'a T {
    refer(at.cast::<T>()).expect("join world: a NULL record")
}

/// A status text into a C buffer of `cap` bytes (C's `char *out, size_t cap`).
fn text(out: *mut c_char, cap: usize, write: fn(&mut [u8])) {
    write(slice_mut(out.cast::<u8>(), cap));
}

/// A comparator for C: the order of the two records behind the arguments.
fn order<T>(a: *const void, b: *const void, by: fn(&T, &T) -> i32) -> c_int {
    by(record(a), record(b))
}

x4::c_api! {
    module "session/join/join_world" prefix x4jwd;
    functions {
        fn join_path_shape(r: *const PathRecord, n: u32) -> c_int = flag(shapes_flight::path(table(r, n)));
        fn join_flight_shape(f: *const FlightRecord, nf: u32, sp: *const SplineRecord, ns: u32) -> c_int =
            flag(shapes_flight::flight(table(f, nf), table(sp, ns)));
        fn join_agent_shape(f: *const FlightRecord, nf: u32, a: *const AgentRecord, na: u32) -> c_int =
            flag(shapes_flight::agent(table(f, nf), table(a, na)));
        fn join_route_shape(a: *const AgentRecord, na: u32, r: *const RouteRecord, nr: u32) -> c_int =
            flag(shapes_flight::route(table(a, na), table(r, nr)));
        fn join_param_shape(a: *const AgentRecord, na: u32, p: *const ParamRecord, np: u32) -> c_int =
            flag(shapes_flight::param(table(a, na), table(p, np)));
        fn join_dock_shape(d: *const DockRecord, n: u32) -> c_int = flag(shapes_flight::dock(table(d, n)));
        fn join_steer_shape(f: *const FlightRecord, nf: u32, s: *const SteerRecord, ns: u32, p: *const RouteRecord,
                            np: u32) -> c_int =
            flag(shapes_flight::steer(table(f, nf), table(s, ns), table(p, np)));
        fn join_splm_shape(m: *const SplmRecord, nm: u32, e: *const SplmeRecord, ne: u32, g: *const SplineRecord,
                           ng: u32) -> c_int =
            flag(shapes_flight::splm(table(m, nm), table(e, ne), table(g, ng)));
        fn join_solver_shape(s: *const SolverRecord, n: u32) -> c_int = flag(shapes_census::solver(table(s, n)));
        fn join_bullet_shape(s: *const BulletRecord, n: u32) -> c_int = flag(shapes_census::bullet(table(s, n)));
        fn join_grav_shape(g: *const GravRecord, ng: u32, c: *const GravcRecord, nc: u32, s: *const GravsRecord,
                           ns: u32) -> c_int =
            flag(shapes_census::grav(table(g, ng), table(c, nc), table(s, ns)));
        fn join_gravn_shape(g: *const GravnRecord, n: u32) -> c_int = flag(shapes_census::gravn(table(g, n)));
        fn join_gravp_shape(g: *const GravpRecord, n: u32) -> c_int = flag(shapes_census::gravp(table(g, n)));
        fn join_gravq_shape(g: *const GravqRecord, n: u32) -> c_int = flag(shapes_census::gravq(table(g, n)));
        fn join_jobe_shape(j: *const JobeRecord, n: u32) -> c_int = flag(shapes_census::jobe(table(j, n)));
        fn join_evqt_shape(v: *const EvqtRecord, n: u32) -> c_int = flag(shapes_census::evqt(table(v, n)));
        fn join_gravd_shape(g: *const GravdRecord, n: u32) -> c_int = flag(shapes_census::gravd(table(g, n)));
        fn join_viewk_shape(k: *const ViewkRecord, nk: u32, c: *const ViewkcRecord, nc: u32) -> c_int =
            flag(shapes_census::viewk(table(k, nk), table(c, nc)));
        fn join_hwcf_shape(r: *const HwcfRecord, n: u32) -> c_int = flag(shapes_census::hwcf(table(r, n)));
        fn join_bullet_cmp(a: *const void, b: *const void) -> c_int = order(a, b, bullet_order);
        fn join_gravn_cmp(a: *const void, b: *const void) -> c_int = order(a, b, gravn_order);
        fn join_gravp_cmp(a: *const void, b: *const void) -> c_int = order(a, b, gravp_order);
        fn join_gravd_cmp(a: *const void, b: *const void) -> c_int = order(a, b, gravd_order);
        fn join_evqt_cmp(a: *const void, b: *const void) -> c_int = order(a, b, evqt_order);
        fn jcw_text(out: *mut c_char, cap: usize) = text(out, cap, status_write::capture_world);
        fn join_nav_fields_text(out: *mut c_char, cap: usize) = text(out, cap, status_write::nav_fields);
        fn join_agent_fields_text(out: *mut c_char, cap: usize) = text(out, cap, status_write::agent_fields);
        fn join_attn_high_text(out: *mut c_char, cap: usize) = text(out, cap, status_write::attn_high);
        fn join_agent_field(r: *const AgentRecord, f: c_uint) -> u32 =
            status_write::agent_field(record(r.cast::<void>()), f);
    }
    imports {
        fn steer_ranges_c() -> *const SteerRange = "join_steer_ranges";
        fn steer_classes_c() -> *const SteerClass = "join_steer_classes";
        fn jcw_count_c() -> c_uint = "jcw_n";
        fn jcw_us_c(i: c_uint) -> u64 = "jcw_us[i]";
        fn jcw_name_c(i: c_uint) -> *const c_char = "jcw_name[i]";
        fn nav_field_c(f: c_uint) -> u64 = "join_rx.nav_field[f]";
        fn agent_field_c(i: c_uint) -> u64 = "join_rx.agent_field[i]";
        fn agent_field_name_c(i: c_uint) -> *const c_char = "join_agent_field_names[i]";
        fn attn_high_count_c() -> c_uint = "join_attn_high_n";
        fn attn_high_portable_c(i: c_uint) -> u64 = "join_attn_high_ids[i].portable";
        fn attn_high_from_c(i: c_uint) -> u32 = "join_attn_high_ids[i].from";
        fn attn_high_to_c(i: c_uint) -> u32 = "join_attn_high_ids[i].to";
    }
    constants {
        JOIN_PATH_KIND_MANAGER = PATH_KIND_MANAGER;
        JOIN_PATH_KIND_BATCH = PATH_KIND_BATCH;
        JOIN_PATH_KIND_MEMBER = PATH_KIND_MEMBER;
        JOIN_PATH_KIND_PENDING = PATH_KIND_PENDING;
        JOIN_PATH_LOCAL = PATH_LOCAL;
        JOIN_PATH_BATCHES_MAX = PATH_BATCHES_MAX;
        JOIN_PATH_LIST_MAX = PATH_LIST_MAX;
        JOIN_FLIGHT_STATE = FLIGHT_STATE;
        JOIN_FLIGHT_SEGMENTS = FLIGHT_SEGMENTS;
        JOIN_FLIGHT_PAIRS = FLIGHT_PAIRS;
        JOIN_FLIGHT_SEGMENT = FLIGHT_SEGMENT;
        JOIN_FLIGHT_PAIRS_PER = FLIGHT_PAIRS_PER;
        JOIN_FLIGHT_OTHER = FLIGHT_OTHER;
        JOIN_FLIGHT_UNCARRIED = FLIGHT_UNCARRIED;
        JOIN_FLIGHT_BEZIER_AT = FLIGHT_BEZIER_AT;
        JOIN_FLIGHT_LINEAR = FLIGHT_LINEAR;
        JOIN_FLIGHT_IMAGE = x4::image::IMAGE_SPAN;
        JOIN_AGENT_VALUES = AGENT_VALUES;
        JOIN_AGENT_FLAGS = AGENT_FLAGS;
        JOIN_AGENT_FLAG_COUNT = AGENT_FLAG_COUNT;
        JOIN_ROUTE_REFS = ROUTE_REFS;
        JOIN_ROUTE_DATA = ROUTE_DATA;
        JOIN_ROUTE_POINTS = ROUTE_POINTS;
        JOIN_ROUTE_HEAD = ROUTE_HEAD;
        JOIN_ROUTE_POINT = ROUTE_POINT;
        JOIN_ROUTE_UNMAPPED = ROUTE_UNMAPPED;
        JOIN_ROUTE_SUB = ROUTE_SUB;
        JOIN_ROUTE_CONN = ROUTE_CONN;
        JOIN_ROUTE_SUB_CONN = ROUTE_SUB_CONN;
        JOIN_ROUTE_OTHER = ROUTE_OTHER;
        JOIN_ROUTE_LINEAR = ROUTE_LINEAR;
        JOIN_PARAM_ROLES = PARAM_ROLES;
        JOIN_PARAM_SLOT = PARAM_SLOT;
        JOIN_DOCK_VECTORS = DOCK_VECTORS;
        DOCK_CONTROLLER_VTABLE = shapes_flight::DOCK_VTABLE;
        UNDOCK_CONTROLLER_VTABLE = shapes_flight::UNDOCK_VTABLE;
        JOIN_STEER_MODEL = STEER_MODEL;
        JOIN_STEER_STATE = STEER_STATE;
        JOIN_STEER_UNCARRIED0 = STEER_UNCARRIED0;
        JOIN_STEER_POINTS = STEER_POINTS;
        JOIN_STEER_VTABLE = STEER_VTABLE;
        JOIN_STEER_LIST = STEER_LIST;
        JOIN_STEER_NRANGES = STEER_NRANGES;
        JOIN_STEER_NCLASSES = STEER_NCLASSES;
        JOIN_SOLVER_BYTES = SOLVER_BYTES;
        JOIN_SOLVER_POINTERS = SOLVER_POINTERS;
        JOIN_SOLVER_OVERFLOW = SOLVER_OVERFLOW;
        JOIN_BULLET_BYTES = BULLET_BYTES;
        JOIN_BULLET_MOTION = BULLET_MOTION;
        JOIN_BULLET_MACRO = BULLET_MACRO;
        JOIN_BULLET_NO_SHOOTER = BULLET_NO_SHOOTER;
        JOIN_BULLET_NO_MACRO = BULLET_NO_MACRO;
        JOIN_BULLET_NO_MOTION = BULLET_NO_MOTION;
        JOIN_GRAV_BYTES = GRAV_BYTES;
        JOIN_GRAV_LISTS = GRAV_LISTS;
        JOIN_GRAV_ACTIVE = GRAV_ACTIVE;
        JOIN_GRAV_UNCARRIED = GRAV_UNCARRIED;
        JOIN_GRAVC_UNMAPPED = GRAVC_UNMAPPED;
        JOIN_GRAVS_SECTOR = GRAVS_SECTOR;
        JOIN_GRAVS_CURSOR = GRAVS_CURSOR;
        JOIN_GRAVS_UNMAPPED = GRAVS_UNMAPPED;
        JOIN_GRAVS_SEEN = GRAVS_SEEN;
        JOIN_GRAV_ACTIVE_VT = shapes_census::GRAV_ACTIVE_VT;
        JOIN_GRAV_PASSIVE_VT = shapes_census::GRAV_PASSIVE_VT;
        JOIN_SPLM_BYTES = SPLM_BYTES;
        JOIN_SPLM_ENTRIES = SPLM_ENTRIES;
        JOIN_SPLM_REQUESTS = SPLM_REQUESTS;
        JOIN_SPLM_UNCARRIED = SPLM_UNCARRIED;
        JOIN_SPLME_SPLINE = SPLME_SPLINE;
        JOIN_GRAVN_NONE = GRAVN_NONE;
        JOIN_GRAVP_PRESENT = GRAVP_PRESENT;
        JOIN_GRAVQ_UNMAPPED = GRAVQ_UNMAPPED;
        JOIN_JOBE_CURSOR = JOBE_CURSOR;
        JOIN_EVQT_UNMAPPED = EVQT_UNMAPPED;
        JOIN_EVQT_RUNTIME = EVQT_RUNTIME;
        JOIN_EVQT_PAYLOAD = EVQT_PAYLOAD;
        JOIN_VIEWK_CHILDREN = VIEWK_CHILDREN;
        JOIN_VIEWK_UNMAPPED = VIEWK_UNMAPPED;
        JOIN_VIEWK_UNREAD = VIEWK_UNREAD;
        JOIN_HWCF_MAX = HWCF_MAX;
        JCW_MAX = status_write::JCW_MAX;
        JOIN_NAVF_COUNT = status_write::NAVF_COUNT;
        JOIN_AGENT_FIELDS = status_write::AGENT_FIELDS;
        JOIN_ATTN_HIGH_IDS = status_write::ATTN_IDS;
    }
    layouts {
        type join_path_rec = PathRecord { portable: portable, kind: kind, vector: vector, batch: batch,
                                          position: position, value: value, flags: flags };
        type join_flight_rec = FlightRecord { portable: portable, kind: kind, flags: flags, segments: segments,
                                              pairs: pairs, state: state, reserved: reserved };
        type join_spline_rec = SplineRecord { portable: portable, part: part, index: index, data: data };
        type join_agent_rec = AgentRecord { portable: portable, value: value, flag: flag, waypoints: waypoints,
                                            pending: pending, members: members, formation: formation,
                                            reserved: reserved };
        type join_route_rec = RouteRecord { portable: portable, kind: kind, list: list, index: index, flags: flags,
                                            reserved: reserved, ref: refs, data: data };
        type join_param_rec = ParamRecord { portable: portable, flags: flags, reserved: reserved, slot: slot };
        type join_dock_rec = DockRecord { portable: portable, kind: kind, flags: flags, time: time,
                                          animation: animation, option: option, reserved: reserved, xyz: xyz };
        type join_steer_rec = SteerRecord { portable: portable, flags: flags, kind: kind, ref: refs,
                                            behaviour: behaviour, points: points, contacts: contacts,
                                            reserved: reserved, model: model, state: state };
        type join_solver_rec = SolverRecord { portable: portable, flags: flags, kind: kind, pointers: pointers,
                                              reserved: reserved, pointer: pointer, data: data };
        type join_bullet_rec = BulletRecord { zone: zone, shooter: shooter, position: position, index: index,
                                              flags: flags, motion_kind: motion_kind, macro: macro_name,
                                              bullet: bullet, motion: motion };
        type join_grav_rec = GravRecord { portable: portable, kind: kind, flags: flags, count: count, unit: unit };
        type join_gravc_rec = GravcRecord { portable: portable, list: list, index: index, contact: contact,
                                            flags: flags, reserved: reserved };
        type join_gravs_rec = GravsRecord { portable: portable, value: value, kind: kind, index: index,
                                            flags: flags, reserved: reserved };
        type join_splm_rec = SplmRecord { portable: portable, flags: flags, entries: entries, requests: requests,
                                          segments: segments, pairs: pairs, reserved: reserved, model: model };
        type join_splme_rec = SplmeRecord { portable: portable, list: list, index: index, flags: flags,
                                            segments: segments, pairs: pairs, reserved: reserved, entry: entry,
                                            spline: spline };
        type join_gravn_rec = GravnRecord { sector: sector, zone: zone, neighbour: neighbour, flags: flags,
                                            reserved: reserved };
        type join_gravp_rec = GravpRecord { portable: portable, rel: rel, flags: flags, pose: pose };
        type join_gravq_rec = GravqRecord { portable: portable, index: index, kind: kind, flags: flags,
                                            event: event, time: time, q: q };
        type join_jobe_rec = JobeRecord { last: last, flags: flags, len: len, cursor: cursor };
        type join_evqt_rec = EvqtRecord { portable: portable, cls: cls, type: event_type, index: index,
                                          flags: flags, time: time };
        type join_gravd_rec = GravdRecord { portable: portable, parent: parent, rel: rel, flags: flags };
        type join_viewk_rec = ViewkRecord { portable: portable, rel: rel, flags: flags, vflags: vflags,
                                            count: count };
        type join_viewkc_rec = ViewkcRecord { portable: portable, child: child, rel: rel, index: index };
        type join_hwcf_rec = HwcfRecord { portable: portable, index: index, count: count, frac: frac };
        type join_steer_range = SteerRange { at: at, len: len, vectors: vectors };
        type join_steer_class = SteerClass { vtable: vtable, n: n, r: r };
    }
}
