//! What the C unit sees of region camera's Rust parts (tools/dev/rust_shell.py), and what they take from the parts
//! still in C (region_camera_parts.h's shared state and tables, check.h and the other kept parts), from mass traffic's
//! two passes and from traffic_rows.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::c_void;

use x4::Address;
use x4::c::*;

use x4::call::IsClassByte;
use x4::data::component;

use super::highway::highway_frames_apply::PoseBuffer;
use super::highway::{highway_rows_log, pick_rows_show};
use super::near::{camera_probes_count, xs_details_resolve};
use super::pick_rows_log::Extra;
use super::poses_latch::{PoseCopy, PoseEntry};
use super::region_ancestors_resolve::Which;
use super::region_position_get::Position;
use super::shape::shape_interval_compute::BoundsBuffer;
use super::shape::{
    shape_interval_compute, shape_keys_find, shape_points_latch, sound_words_set, thread_class_get,
};
use super::standin_answers_get::SceneAnswer;
use super::state::{
    ActivateFn, BoundsFn, CollectFn, EffectFn, GetOffsetFn, GtrFn, HwSetFn, LaneCameraFn, PoseAtFn,
    ProbeDistanceFn, ProbeOffsetFn, ProbeVectorFn, ProbeWalkFn, RandFn, RsimAncestorFn, RsimDistanceFn,
    RsimPositionFn, SHAPE_KEY_TABLE, STATE, XsDistanceFn, XsExternalFn, XsTargetFn, ZoneTestFn,
};
use super::types::{
    BANK, CAMERA_IN_MANAGER, CAMERA_IN_UNIVERSE, CAMERA_SIZE, CAMERAS, EFFECT_CAMERA_CALL, EFFECT_ROWS,
    HWROW_CALL, HWROW_RING, MANAGER, MANAGER2, PLAYER_IN_UNIVERSE, POSE_DEPTH, PROBE_CALL, PROBE_SITES,
    RSIM_CLUSTER_CALL, RSIM_EFFECT_CALL, RSIM_POSITION_CALL, RSIM_SECTOR_CALL, SHADOW, SHAPE_INTERVAL_CALL,
    SHAPE_KEYS, SHAPE_RNG_DOMAIN, SHAPE_UPDATE_CALL, SITES, SOUND_CALL, STANDINS, THUNK_SIZE,
    XS_DISTANCE_CALL, XS_EXTERNAL_CALL, XS_TARGET_CALL, call, group, object, row_group, slot,
};
use super::{
    ancestors_find, controllable_resolve, effect_camera_resolve, effect_rows_log, mining_near_resolve,
    object_standin_resolve, passes_check, pick_rows_log, policy_thunks_write, poses_latch,
    region_ancestors_resolve, region_position_get, slots_locate, stand_ins_resolve, standin_answers_get,
    standin_camera_write, traffic_activation_log, traffic_camera_resolve, transform_compute, transform_get,
    world_watch, zone_tests_filter,
};

/// The aligned keys' table length by its C name (an array length).
const RC_SHAPE_KEYS: usize = SHAPE_KEYS;

/// The effect rows' ring length by its C name (an array length).
const RC_EFFECT_ROW_RING: usize = EFFECT_ROWS;
/// The last player slot (players 1..8; C's PILOT_SLOTS).
pub const PILOT_LAST_SLOT: u32 = 8;
/// world_identity_key's class for "no key" (C's WORLD_KEY_NONE).
pub const WORLD_KEY_NONE: u32 = 2;

/// An effect deferral row (C's rc_effect_row_t), as the ring keeps it.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct EffectRow {
    /// The tick the effect was created in.
    pub tick: u64,
    /// The owner's world identity key.
    pub key: u64,
    /// The shot time (a double's bits).
    pub time: u64,
    /// The thread's game time (a double's bits).
    pub now: u64,
    /// The thread's random word.
    pub word: u64,
    /// The element's delay (a float's bits).
    pub delay: u32,
    /// The effect shows later than now.
    pub deferred: u8,
    /// The owner's key class.
    pub klass: u8,
    /// A read failed.
    pub unreadable: u8,
}

impl EffectRow {
    /// An empty row (C's zeroed ring).
    pub const ZERO: EffectRow = EffectRow {
        tick: 0,
        key: 0,
        time: 0,
        now: 0,
        word: 0,
        delay: 0,
        deferred: 0,
        klass: 0,
        unreadable: 0,
    };
}

/// View points, one stand-in each (view_points' VIEW_MAX: C's array length).
const VIEW_MAX: usize = STANDINS;

/// A policy row (C's rc_pick_row_t), as C's ring keeps it.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct PickRow {
    /// The tick the row was written in.
    pub tick: u64,
    /// The object's world identity key (0 without a runtime ID).
    pub key: u64,
    /// The object's runtime ID (its zone's for a mass traffic object).
    pub runtime: u64,
    /// Which decision (a site number, 0x101..).
    pub site: u32,
    /// The first counter.
    pub a: u32,
    /// The second counter.
    pub b: u32,
    /// The third counter.
    pub pend: u32,
    /// The stand-in chosen.
    pub two: u8,
    /// Who decided: 1 the MoveWorker, 2 the frame thread, 3 another thread.
    pub mover: u8,
    /// The row has a position.
    pub has_pos: u8,
    /// The row has the counters.
    pub has_ab: u8,
    /// The position.
    pub pos: [f32; 3],
}

/// A page slot as C's `void *volatile *`.
fn slot_c(slot: Address) -> *mut Volatile<*mut c_void> {
    slot.as_c().cast()
}

x4::c_api! {
    module "determinism/attention/region_camera" prefix x4rc;
    state {
        rc_gone: Volatile<c_long> = STATE.gone;
        rc_universe: Volatile<*mut c_void> = STATE.universe;
        rc_gone_asks: Volatile<i64> = STATE.gone_asks;
        rc_gone_offs: Volatile<i64> = STATE.gone_offs;
        rc_standins_max: c_uint = STATE.standins_max;
        rc_standins_armed: c_uint = STATE.standins_armed;
        rc_k_next: [c_uint; VIEW_MAX] = STATE.k_next;
        rc_more: Volatile<c_long> = STATE.more;
        rc_k_sector: [Volatile<*mut c_void>; VIEW_MAX] = STATE.k_sector;
        rc_k_cluster: [Volatile<*mut c_void>; VIEW_MAX] = STATE.k_cluster;
        rc_k_zone: [Volatile<*mut c_void>; VIEW_MAX] = STATE.k_zone;
        rc_zone_test_native: Option<extern "C" fn(Opaque, *mut f32, Opaque)> = STATE.zone_test_native;
        rc_activate_native: Option<extern "C" fn(Opaque)> = STATE.activate_native;
        rc_collect_native: Option<extern "C" fn(Opaque, *mut Opaque) -> Opaque> = STATE.collect_native;
        rc_lane_camera_native: Option<extern "C" fn(Opaque, *mut f32, Opaque) -> Opaque> = STATE.lane_camera_native;
        rc_fill_views: c_int = STATE.fill_views;
        rc_fv_highway: c_uint = STATE.fv_highway;
        rc_fv_thread: c_ulong = STATE.fv_thread;
        rc_fv_camera: [f32; 4] = STATE.fv_camera;
        rc_effect_policy_own: Volatile<i64> = STATE.effect_policy_own;
        rc_effect_policy_standin: Volatile<i64> = STATE.effect_policy_standin;
        rc_effect_policy_near: Volatile<i64> = STATE.effect_policy_near;
        rc_effect_policy_first: Volatile<i64> = STATE.effect_policy_first;
        rc_effect_native: Option<extern "C" fn(Opaque, Opaque, Opaque, Opaque) -> Opaque> = STATE.effect_native;
        rc_get_offset_native: Option<extern "C" fn(Opaque, Opaque)> = STATE.get_offset_native;
        rc_vp_sector: [Volatile<*mut c_void>; VIEW_MAX] = STATE.vp_sector;
        rc_effect_ring: [EffectRow; RC_EFFECT_ROW_RING] = STATE.effect_ring;
        rc_effect_rows: Volatile<i64> = STATE.effect_rows;
        rc_gtr_native: Option<extern "C" fn(Opaque, *mut f32, f64, Opaque, u8)> = STATE.gtr_native;
        rc_identity: [f32; 16] = STATE.identity;
        rc_poses: [PoseCopy; 2] = STATE.poses;
        rc_pose_side: Volatile<c_long> = STATE.pose_side;
        rc_pose_thread: Volatile<c_ulong> = STATE.pose_thread;
        rc_rsim: c_int = STATE.rsim;
        rc_rsim_view: Volatile<*mut c_void> = STATE.rsim_view;
        rc_fs_cluster_id: u64 = STATE.fs_cluster_id;
        rc_rsim_object: *mut c_void = STATE.rsim_object;
        rc_rsim_parents: Volatile<i64> = STATE.rsim_parents;
        rc_rsim_moved: Volatile<i64> = STATE.rsim_moved;
        rc_rsim_max: f32 = STATE.rsim_max;
        rc_rsim_ancestor_native: [Option<extern "C" fn(Opaque, *mut Opaque, u8) -> *mut Opaque>; 2] = STATE.rsim_ancestor_native;
        rc_rsim_position_native: Option<extern "C" fn(Opaque, *mut f32, Opaque) -> *mut f32> = STATE.rsim_position_native;
        rc_rsim_distance_native: Option<extern "C" fn(Opaque, *mut f32, Opaque, u32, u64, f32) -> f32> = STATE.rsim_distance_native;
        rc_rsim_effects: Volatile<i64> = STATE.rsim_effects;
        rc_rsim_zone_calls: Volatile<i64> = STATE.rsim_zone_calls;
        rc_rsim_zones: Volatile<i64> = STATE.rsim_zones;
        rc_mining_calls: Volatile<i64> = STATE.mining_calls;
        rc_mining_near_count: Volatile<i64> = STATE.mining_near_count;
        rc_mining_foreign: Volatile<i64> = STATE.mining_foreign;
        rc_hw_speed_keyed: Volatile<i64> = STATE.hw_speed_keyed;
        rc_hw_speed_unmapped: Volatile<i64> = STATE.hw_speed_unmapped;
        rc_shape_points: [Volatile<*mut c_void>; VIEW_MAX] = STATE.shape_points;
        rc_shape_sectors: [Volatile<*mut c_void>; VIEW_MAX] = STATE.shape_sectors;
        rc_shape_clusters: [Volatile<*mut c_void>; VIEW_MAX] = STATE.shape_clusters;
        rc_shape_own: Volatile<c_long> = STATE.shape_own;
        rc_shape_count: Volatile<c_long> = STATE.shape_count;
        rc_shape_keys: [Volatile<i64>; RC_SHAPE_KEYS] = SHAPE_KEY_TABLE;
        rc_shape_aligned: Volatile<i64> = STATE.shape_aligned;
        rc_shape_unmapped: Volatile<i64> = STATE.shape_unmapped;
        rc_shape_near: Volatile<i64> = STATE.shape_near;
        rc_shape_far: Volatile<i64> = STATE.shape_far;
        rc_shape_native: Volatile<i64> = STATE.shape_native;
        rc_shape_unkeyed: Volatile<i64> = STATE.shape_unkeyed;
        rc_shape_update_native: Option<extern "C" fn(Opaque, Opaque, u8) -> c_char> = STATE.shape_update_native;
        rc_shape_interval_native: Option<extern "C" fn(Opaque, Opaque) -> f32> = STATE.shape_interval_native;
        rc_shape_macro_native: Option<extern "C" fn(Opaque) -> *mut u8> = STATE.shape_macro_native;
        rc_shape_rand_native: Option<extern "C" fn(*mut c_void, f32) -> f32> = STATE.shape_rand_native;
        rc_sound_float_native: Option<extern "C" fn(*mut c_void, f32) -> f32> = STATE.sound_float_native;
        rc_sound_choice_native: Option<extern "C" fn(Opaque, Opaque, Opaque, Opaque) -> u64> = STATE.sound_choice_native;
        rc_sound_seeds: Volatile<i64> = STATE.sound_seeds;
        rc_xs_external_native: Option<extern "C" fn() -> c_char> = STATE.xs_external_native;
        rc_xs_distance_native: Option<extern "C" fn(Opaque) -> f32> = STATE.xs_distance_native;
        rc_xs_target_native: Option<extern "C" fn(Opaque, *mut Opaque) -> *mut Opaque> = STATE.xs_target_native;
        rc_xs_near: Volatile<i64> = STATE.xs_near;
        rc_xs_far: Volatile<i64> = STATE.xs_far;
        rc_xs_targets: Volatile<i64> = STATE.xs_targets;
        rc_vpl_count: Option<extern "C" fn() -> c_uint> = STATE.vpl_count;
        rc_vpl_target: Option<extern "C" fn(c_uint) -> u64> = STATE.vpl_target;
        rc_vpl_external: Option<extern "C" fn(c_uint) -> c_int> = STATE.vpl_external;
        rc_vpl_ship: Option<extern "C" fn(c_uint) -> Opaque> = STATE.vpl_ship;
        rc_probe_crystal_far: Volatile<i64> = STATE.probe_crystal_far;
        rc_probe_distance_native: Option<extern "C" fn(Opaque, Opaque) -> f32> = STATE.probe_distance_native;
        rc_probe_walk_native: Option<extern "C" fn(Opaque, *mut Opaque) -> *mut Opaque> = STATE.probe_walk_native;
        rc_probe_vector_native: Option<extern "C" fn(Opaque, *mut f32, Opaque) -> Opaque> = STATE.probe_vector_native;
        rc_probe_offset_native: Option<extern "C" fn(Opaque, *mut f32, f64, Opaque) -> Opaque> =
            STATE.probe_offset_native;
        rc_hw_rows: Volatile<i64> = STATE.hw_rows;
        rc_hw_from: u64 = STATE.hw_from;
        rc_hw_to: u64 = STATE.hw_to;
        rc_hw_offset_native: Option<extern "C" fn(Opaque, *mut f32, f64, Opaque) -> Opaque> = STATE.hw_offset_native;
        rc_hw_set_native: Option<extern "C" fn(Opaque, f32)> = STATE.hw_set_native;
        rc_hw_now_test: *const f64 = STATE.hw_now_test;
    }
    functions {
        fn rc_passes_idle() -> c_int = flag(passes_check::passes_idle());
        fn rc_manager_camera() -> *mut Volatile<*mut c_void> = slot_c(slots_locate::manager_camera());
        fn rc_shadow_player() -> *mut Volatile<*mut c_void> = slot_c(slots_locate::shadow_player());
        fn rc_shadow_camera() -> *mut Volatile<*mut c_void> = slot_c(slots_locate::shadow_camera());
        fn rc_manager2_camera() -> *mut Volatile<*mut c_void> = slot_c(slots_locate::manager2_camera());
        fn rc_k_manager_camera(k: c_uint) -> *mut Volatile<*mut c_void> = slot_c(slots_locate::k_manager_camera(k));
        fn rc_world_gone() -> c_int = flag(world_watch::world_gone());
        fn rc_teardown_watch() = world_watch::teardown_watch();
        fn rc_standin(slot: *mut Volatile<*mut c_void>) -> *mut c_void =
            world_watch::standin(Address::new(slot as usize)).as_c().cast();
        fn rc_write_camera(camera: Address, viewpoint: Opaque) = standin_camera_write::write_camera(camera, viewpoint);
        fn rc_object_two(object: Opaque, kind: c_uint) -> c_int =
            flag(object_standin_resolve::object_two(address(object), kind));
        fn rc_object_k(object: Opaque, kind: c_uint) -> c_int = object_standin_resolve::object_k(address(object), kind);
        fn rc_k_cluster_of(k: c_uint) -> Opaque = Opaque::of_value(object_standin_resolve::k_cluster_of(k).value());
        fn rc_pick_note_full(site: u32, object: Opaque, kind: c_uint, two: c_int, pos: *const f32, ab: *const u32) =
            pick_rows_log::note(site, address(object), kind, two, extra_of(pos, ab));
        fn rc_pick_note_pos(site: u32, object: Opaque, kind: c_uint, two: c_int, pos: *const f32) =
            pick_rows_log::note(site, address(object), kind, two, extra_of(pos, core::ptr::null()));
        fn rc_pick_note(site: u32, object: Opaque, kind: c_uint, two: c_int) =
            pick_rows_log::note(site, address(object), kind, two, Extra::None);
        fn rc_pick_note_ab(site: u32, object: Opaque, kind: c_uint, two: c_int, a: u32, b: u32, pend: u32) =
            pick_rows_log::note(site, address(object), kind, two, Extra::Counters([a, b, pend]));
        fn rc_camera_k(camera: *const c_void) -> c_int = traffic_camera_resolve::camera_k(Address::new(camera as usize));
        fn rc_is_camera2(camera: *const c_void) -> c_int =
            flag(traffic_camera_resolve::is_camera2(Address::new(camera as usize)));
        #[hook] fn rc_zone_test(component: Opaque, out: *mut f32, camera: Opaque) =
            traffic_camera_resolve::zone_test(address(component), Address::new(out as usize), address(camera));
        #[hook] fn rc_lane_camera(camera: Opaque, out: *mut f32, frame_zone: Opaque) -> Opaque = {
            let answer = traffic_camera_resolve::lane_camera(
                address(camera), Address::new(out as usize), address(frame_zone));
            Opaque::of_value(answer.value())
        };
        #[hook] fn rc_activate_pass(traffic: Opaque) = traffic_activation_log::activate(0, address(traffic));
        #[hook] fn rc_activate_update_a(traffic: Opaque) = traffic_activation_log::activate(1, address(traffic));
        #[hook] fn rc_activate_update_b(traffic: Opaque) = traffic_activation_log::activate(2, address(traffic));
        #[hook] fn rc_camera_zone(unused: Opaque, out: *mut Opaque) -> *mut Opaque =
            out_c(standin_answers_get::camera_zone(unused, Address::new(out as usize)));
        #[hook] fn rc_camera_sector(unused: Opaque, out: *mut Opaque, object: Opaque) -> *mut Opaque =
            out_c(standin_answers_get::camera_sector(unused, Address::new(out as usize), address(object)));
        fn rc_is_class(object: Opaque, klass: c_int) -> c_int =
            flag(standin_answers_get::is_class(address(object), klass as u32));
        fn rc_two_sectors() -> c_int = flag(standin_answers_get::two_sectors());
        fn rc_controllable_of(camera: Opaque) -> Address = controllable_resolve::controllable_of(address(camera));
        #[hook] fn rc_controllable_a(unused: Opaque, out: *mut Opaque) -> *mut Opaque =
            out_c(controllable_resolve::controllable(4, unused, Address::new(out as usize)));
        #[hook] fn rc_controllable_b(unused: Opaque, out: *mut Opaque) -> *mut Opaque =
            out_c(controllable_resolve::controllable(5, unused, Address::new(out as usize)));
        fn rc_effect_sector(owner: Address) -> Opaque =
            Opaque::of_value(effect_camera_resolve::owner_sector(owner).value());
        #[hook] fn rc_effect_camera(unused: Opaque, out: Opaque, frame: Address, owner: Address) -> Opaque =
            Opaque::of_value(effect_camera_resolve::effect_camera(unused, address(out), frame, owner).value());
        #[hook] fn rc_active_camera(object: Opaque) -> Opaque =
            Opaque::of_value(standin_answers_get::active_camera(address(object)).value());
        #[hook] fn rc_scene_sector6(unused: Opaque, out: *mut Opaque) -> *mut Opaque = scene(6, unused, out, SceneAnswer::Sector);
        #[hook] fn rc_scene_zone7(unused: Opaque, out: *mut Opaque) -> *mut Opaque = scene(7, unused, out, SceneAnswer::Zone);
        #[hook] fn rc_scene_active8() -> Opaque = Opaque::of_value(standin_answers_get::scene_active().value());
        #[hook] fn rc_scene_sector9(unused: Opaque, out: *mut Opaque) -> *mut Opaque = scene(9, unused, out, SceneAnswer::Sector);
        #[hook] fn rc_scene_sector10(unused: Opaque, out: *mut Opaque) -> *mut Opaque =
            scene(10, unused, out, SceneAnswer::Sector);
        #[hook] fn rc_context_events(camera: Opaque, old_parent: Opaque, new_parent: Opaque) =
            standin_answers_get::context_events(address(camera), old_parent, new_parent);
        fn rc_effect_note(element: u64, context: u64, time: u64) = effect_rows_log::note(element, context, time);
        #[hook] fn rc_effect_creator(a1: Opaque, a2: Opaque, a3: Opaque, a4: Opaque, a5: u64, a6: u64, a7: u64, a8: u64, a9: u64, a10: u64, a11: u64, a12: u64) -> Opaque = {
            stub_count(3);
            effect_rows_log::note(a5, a6, a8);
            creator_x4(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12)
        };
        fn rc_effect_row(index: u64, out: *mut c_char, cap: usize) -> c_int = {
            let mut row = x4::Row::begin_c(out, cap);
            effect_rows_log::effect_row(index, &mut row)
        };
        #[hook] fn rc_collect(traffic: Opaque, vector: *mut Opaque) -> Opaque = Opaque::of_value(
            traffic_activation_log::collect(address(traffic), Address::new(vector as usize)).value());
        fn rc_thread_time() -> f64 = transform_get::thread_time();
        fn rc_gtr(object: Opaque, out: *mut f32, time: f64, ancestor: Opaque) =
            store_pose(out, transform_get::transform_in(address(object), time, address(ancestor)).m);
        fn rc_pose_latch(worker: c_int, running: c_int) -> c_int = flag(poses_latch::latch(worker != 0, running != 0));
        fn rc_pose_reset() = poses_latch::reset();
        fn rc_addref(component: *mut u8) = region_ancestors_resolve::add_reference(Address::new(component as usize));
        fn rc_cached_ancestor(object: Opaque, klass: c_int, itself: c_int) -> Opaque = Opaque::of_value(
            region_ancestors_resolve::cached_ancestor(address(object), klass as u32, itself != 0).value());
        #[hook] fn rc_rsim_sector(object: Opaque, out: *mut Opaque, itself: u8) -> *mut Opaque = out_c(
            region_ancestors_resolve::rsim_ancestor(Which::Sector, address(object), Address::new(out as usize), itself));
        #[hook] fn rc_rsim_cluster(object: Opaque, out: *mut Opaque, itself: u8) -> *mut Opaque = out_c(
            region_ancestors_resolve::rsim_ancestor(Which::Cluster, address(object), Address::new(out as usize), itself));
        #[hook] fn rc_rsim_position(unused: Opaque, out: *mut f32, cluster: Opaque) -> *mut f32 =
            region_position_get::position(unused, Address::new(out as usize), address(cluster)).as_c().cast();
        fn rc_rsim_distance(object: Opaque, point: *mut f32, space: Opaque, flag: u32, e: u64, f: f32) -> f32 =
            region_position_get::distance(address(object), Address::new(point as usize), address(space), flag, e, f);
        #[hook] fn rc_rsim_zone_sector(zone: Opaque) -> usize = zone_tests_filter::zone_sector(address(zone));
        #[hook] fn rc_mining_near(cluster: Opaque, pos: *const f32, frame: Opaque) -> c_int = flag(
            mining_near_resolve::mining_near(address(cluster), Address::new(pos as usize), address(frame)));
        #[hook] fn rc_hw_speed_seed(runtime: u64) -> u64 = mining_near_resolve::speed_seed(runtime);
        #[hook] fn rc_rsim_zone_kept(zone: Opaque) -> c_uint = zone_tests_filter::zone_kept(address(zone));
        fn rc_shape_record_ok(record: *const u8) -> c_int =
            flag(shape_keys_find::record_ok(Address::new(record as usize)));
        fn rc_shape_record_key(key: u64, owner: *const u8, holder: *const c_void) -> u64 =
            shape_keys_find::record_key(key, Address::new(owner as usize), Address::new(holder as usize));
        fn rc_shape_key_first(key: u64) -> c_int = shape_keys_find::key_first(key);
        fn rc_shape_sector(p: *mut u8) -> *mut c_void =
            shape_interval_compute::shape_sector(Address::new(p as usize)).as_c().cast();
        #[hook] fn rc_shape_update(holder: Opaque, owner: Opaque, force: u8) -> c_char =
            shape_interval_compute::update(address(holder), address(owner), force);
        #[hook] fn rc_shape_interval(holder: Opaque, owner: Opaque) -> f32 =
            shape_interval_compute::interval(address(holder), address(owner));
        #[hook] fn rc_sound_float(state: Opaque, range: f32) -> f32 = {
            let _ = state;
            sound_words_set::sound_float(range)
        };
        #[hook] fn rc_sound_choice(a: Opaque, b: Opaque, c: Opaque, d: Opaque) -> u64 =
            sound_words_set::sound_choice(a, b, c, d);
        fn rc_shape_latch() = shape_points_latch::latch();
        #[hook] fn rc_xs_target(ship: Opaque, out: *mut Opaque) -> *mut Opaque =
            out_c(xs_details_resolve::target(address(ship), Address::new(out as usize)));
        #[hook] fn rc_xs_external() -> c_char = xs_details_resolve::external();
        #[hook] fn rc_xs_distance(ship: Opaque) -> f32 = xs_details_resolve::distance(address(ship));
        #[hook] fn rc_probe_crystal(object: Opaque, camera: Opaque) -> f32 =
            camera_probes_count::crystal(address(object), camera);
        #[hook] fn rc_probe_walk1(unused: Opaque, out: *mut Opaque) -> *mut Opaque = probe_walk(1, unused, out);
        #[hook] fn rc_probe_walk2(unused: Opaque, out: *mut Opaque) -> *mut Opaque = probe_walk(2, unused, out);
        #[hook] fn rc_probe_walk3(unused: Opaque, out: *mut Opaque) -> *mut Opaque = probe_walk(3, unused, out);
        #[hook] fn rc_probe_walk4(unused: Opaque, out: *mut Opaque) -> *mut Opaque = probe_walk(4, unused, out);
        #[hook] fn rc_probe_walk5(unused: Opaque, out: *mut Opaque) -> *mut Opaque = probe_walk(5, unused, out);
        #[hook] fn rc_probe_walk6(unused: Opaque, out: *mut Opaque) -> *mut Opaque = probe_walk(6, unused, out);
        #[hook] fn rc_probe_walk7(unused: Opaque, out: *mut Opaque) -> *mut Opaque = probe_walk(7, unused, out);
        #[hook] fn rc_probe_walk8(unused: Opaque, out: *mut Opaque) -> *mut Opaque = probe_walk(8, unused, out);
        #[hook] fn rc_probe_walk9(unused: Opaque, out: *mut Opaque) -> *mut Opaque = probe_walk(9, unused, out);
        #[hook] fn rc_probe_booster_a(a: Opaque, out: *mut f32, camera: Opaque) -> Opaque =
            camera_probes_count::vector(10, a, Address::new(out as usize), camera);
        #[hook] fn rc_probe_booster_b(a: Opaque, out: *mut f32, camera: Opaque) -> Opaque =
            camera_probes_count::vector(11, a, Address::new(out as usize), camera);
        #[hook] fn rc_hw_offset(camera: Opaque, out: *mut f32, time: f64, highway: Opaque) -> Opaque =
            highway_rows_log::offset(camera, Address::new(out as usize), time, address(highway));
        #[hook] fn rc_hw_set_move(highway: Opaque, t: f32) = highway_rows_log::set(1, address(highway), t);
        #[hook] fn rc_hw_set_frame(highway: Opaque, t: f32) = highway_rows_log::set(2, address(highway), t);
        fn rc_hw_row(index: u64, out: *mut c_char, cap: usize) -> c_int = {
            let mut row = x4::Row::begin_c(out, cap);
            highway_rows_log::row(index, &mut row)
        };
        fn rc_hw_rows_arm(ticks: c_uint, from: c_uint) -> c_int = flag(highway_rows_log::rows_arm(ticks, from));
        fn rc_pick_row(index: u64, out: *mut c_char, cap: usize) -> c_int = {
            let mut row = x4::Row::begin_c(out, cap);
            pick_rows_show::pick_row(index, &mut row)
        };
        fn rc_pick_rows_arm(ticks: c_uint, from: u64) -> c_int = flag(pick_rows_show::pick_rows_arm(ticks, from));
        #[hook] fn rc_probe_zone921(camera: Opaque, out: *mut f32, time: f64, frame: Opaque) -> Opaque =
            camera_probes_count::zone921(camera, Address::new(out as usize), time, frame);
        fn rc_thread_class() -> c_uint = thread_class_get::thread_class();
        fn rc_is_below(frame: *mut u8, ancestor: *const c_void) -> c_int =
            flag(thread_class_get::is_below(Address::new(frame as usize), Address::new(ancestor as usize)));
        fn rc_pose_forward(out: *mut f32, lower: *const f32, upper: *const f32) =
            store_pose(out, transform_compute::forward(&load_pose(lower), &load_pose(upper)));
        fn rc_pose_relative(out: *mut f32, ta: *const f32, tb: *const f32) =
            store_pose(out, transform_compute::relative(&load_pose(ta), &load_pose(tb)));
        #[hook] fn rc_pick(object: Opaque, site: u64) -> Opaque =
            Opaque::of_value(stand_ins_resolve::pick(address(object), site).value());
        fn rc_thunk_bytes(site: c_uint, p: *mut u8) -> c_uint =
            policy_thunks_write::thunk_bytes(site, Address::new(p as usize));
        fn rc_ancestor(object: Opaque, klass: c_int) -> Opaque =
            Opaque::of_value(ancestors_find::ancestor(address(object), klass as u32).value());
        fn rc_site_ours(i: c_uint) -> c_int = policy_thunks_write::site_ours(i);
    }
    imports {
        fn armed_groups() -> c_uint = "rc_armed_groups";
        fn installed() -> c_int = "rc_installed";
        fn page() -> Address = "rc_page";
        fn k_manager(k: c_uint) -> c_uint = "rc_k_manager[k]";
        fn standins_off() = "rc_standins_off()";
        fn world_going() -> c_int = "mt_world_going()";
        fn region_task() -> Address = "mt_task(&mt_region)";
        fn region_pass_idle(task: Address) -> c_int = "mt_pass_idle(&mt_region, task)";
        fn traffic_task() -> Address = "mt_task(&mt_traffic)";
        fn traffic_ready(task: Address) -> c_int = "mt_ready(&mt_traffic, task)";
        fn two_sectors() -> c_int = "rc_two_sectors()";
        fn vp2_sector() -> Opaque = "rc_vp2_sector";
        fn vp2_cluster() -> Opaque = "rc_vp2_cluster";
        fn policy() -> c_int = "rc_policy";
        fn k_cameras(k: c_uint) -> c_uint = "rc_k_cameras[k]";
        fn pick_rows_ticks() -> c_uint = "rc_pick_rows_ticks";
        fn k_shadow(k: c_uint) -> c_uint = "rc_k_shadow[k]";
        fn site_object(i: c_uint) -> c_uint = "rc_sites[i].object";
        fn site_slot(i: c_uint) -> c_uint = "rc_sites[i].slot";
        fn site_prefix(i: c_uint, n: c_uint) -> u8 = "rc_sites[i].prefix[n]";
        fn picks_count() = "InterlockedIncrement64(&rc_picks)";
        fn picks_two_count() = "InterlockedIncrement64(&rc_picks_two)";
        fn site_picks_count(i: c_uint) = "InterlockedIncrement64(&rc_site_picks[i])";
        fn pick_entry() -> Address = "(unsigned char *)(void *)rc_pick";
        fn pick_rows_from() -> u64 = "rc_pick_rows_from";
        fn pick_row_put(row: &PickRow) =
            "rc_pick_ring[(uint64_t)(InterlockedIncrement64(&rc_pick_rows) - 1) % RC_PICK_ROWS] = *row";
        fn world_key(runtime: u64, class: &mut c_uint) -> u64 = "world_identity_key(runtime, class)";
        fn stub_count(call: c_uint) = "InterlockedIncrement64(&rc_stub_calls[call])";
        fn call_target(call: c_uint) -> Address = "X4P(rc_calls[call].target)";
        fn thread_word() -> u64 = "tp_thread_word()";
        fn build_dump(traffic: Address) = "tp_build_dump(traffic)";
        fn view_zone() -> Opaque = "rc_view_zone";
        fn view_sector() -> Opaque = "rc_view_sector";
        fn view_sector58() -> Opaque = "rc_view_sector58";
        fn vp2_zone() -> Opaque = "rc_vp2_zone";
        fn fv_highway_zone() -> Opaque = "rc_fv_highway_zone()";
        fn hw_others_asked_count() = "InterlockedIncrement64(&rc_hw_others_asked)";
        fn hw_others_set_count() = "InterlockedIncrement64(&rc_hw_others_set)";
        fn pick_rows_count() -> i64 = "InterlockedCompareExchange64(&rc_pick_rows, 0, 0)";
        fn pick_row_get(index: u64, row: &mut PickRow) = "*row = rc_pick_ring[index]";
        fn pick_rows_set(ticks: c_uint, from: u64) =
            "rc_pick_rows = 0, rc_pick_rows_ticks = ticks, rc_pick_rows_from = from";
        fn context_skipped_count() = "InterlockedIncrement64(&rc_context_skipped)";
        fn context_test() -> Address = "(unsigned char *)(void *)rc_context_native";
        fn seated_ship(k: c_uint) -> Address = "pslots[k].seated ? (unsigned char *)pslots[k].ship : NULL";
        fn view_latched() -> c_uint = "view_latched";
        fn issued_tick() -> u64 = "stats.issued";
        fn fail_shape_keys() = "rc_fail(\"shape_keys\")";
        fn hybrid_view_index() -> c_int = "hyb_view_index";
        fn hybrid_inside(frame: Address) -> c_uint = "hyb_inside(frame)";
        fn mining_dist2(f: &[f32; 16], v: &[f32; 16], pos: Address) -> f32 =
            "rc_mining_dist2(*f, *v, (const float *)pos)";
        fn mining_is_near(best: f32) -> c_int = "rc_mining_is_near(best)";
        fn live_sector(zone: Address) -> Address = "(unsigned char *)tz_live_sector((const unsigned char *)zone)";
        fn ui_thread() -> u32 = "ui_thread";
        fn count_pose_skips() = "InterlockedIncrement64(&mt_pose_skips)";
        fn count_pose_latches() = "InterlockedIncrement64(&mt_pose_latches)";
        fn count_pose_native() = "InterlockedIncrement64(&mt_pose_native)";
        fn count_pose_stale() = "InterlockedIncrement64(&mt_pose_stale)";
        fn count_pose_other_time() = "InterlockedIncrement64(&mt_pose_other_time)";
        fn count_pose_hits() = "InterlockedIncrement64(&mt_pose_hits)";
        fn count_pose_composed() = "InterlockedIncrement64(&mt_pose_composed)";
        fn view_count() -> c_uint = "view_count";
        fn vpl_slot_count() -> c_uint = "vpl_slot_count()";
        fn vpl_soft_target(k: c_uint) -> u64 = "vpl_soft_target(k)";
        fn vpl_external_view(k: c_uint) -> c_int = "vpl_external_view(k)";
        fn pilot_count() -> c_uint = "pilot_slot_count";
        fn pilot_ship(i: c_uint) -> Address = "pilot_slots[i].resolved ? pilot_slots[i].object : NULL";
        fn world_portable(runtime: u64) -> u64 = "world_identity_portable(runtime)";
        fn probe_count(site: c_uint, class: c_uint) = "InterlockedIncrement64(&rc_probe_counts[site][class])";
        fn view_point_object(i: c_uint) -> Address = "(unsigned char *)x4_component_pointer(view_points[i])";
        fn view_id(i: c_uint) -> u64 = "view_ids[i]";
        fn effect_posrot_rows() -> Address = "X4P(RC_EFFECT_POSROT)";
        fn get_offset_x4() -> Address = "X4P(RC_GET_OFFSET)";
        fn creator_x4(a1: Opaque, a2: Opaque, a3: Opaque, a4: Opaque, a5: u64, a6: u64, a7: u64, a8: u64, a9: u64, a10: u64, a11: u64, a12: u64) -> Opaque =
            "((void *(*)(void *, void *, void *, void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))(void *)(X4P(rc_calls[3].target)))(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12)";
    }
    constants {
        VIEW_MAX = VIEW_MAX;
        RC_MANAGER = MANAGER;
        RC_MANAGER2 = MANAGER2;
        RC_SHADOW = SHADOW;
        RC_REGION = group::REGION;
        RC_TRAFFIC = group::TRAFFIC;
        RC_CONTEXT = group::CONTEXT;
        RC_BANK = BANK;
        RC_CAMERA_SIZE = CAMERA_SIZE;
        RC_OBJ_R12 = object::R12;
        RC_OBJ_R12_TRAFFIC = object::R12_TRAFFIC;
        RC_OBJ_NONE = object::NONE;
        RC_OBJ_RDI = object::RDI;
        RC_SLOT_UNIVERSE = slot::UNIVERSE;
        RC_SITES = SITES;
        RC_THUNK_SIZE = THUNK_SIZE;
        RC_ZONE_TEST_CALL = call::ZONE_TEST;
        RC_LANE_CAMERA_CALL = call::LANE_CAMERA;
        RC_ACTIVATE_CALL = call::ACTIVATE;
        RC_COLLECT_CALL = call::COLLECT;
        RC_CAMERAS = CAMERAS;
        RC_EFFECT_ROW_RING = EFFECT_ROWS;
        RC_EFFECT_CAMERA_CALL = EFFECT_CAMERA_CALL;
        RC_CONTEXT_CALL = standin_answers_get::CONTEXT_CALL;
        PILOT_SLOTS = PILOT_LAST_SLOT;
        RC_POSE_DEPTH = POSE_DEPTH;
        RC_RSIM_SECTOR_CALL = RSIM_SECTOR_CALL;
        RC_RSIM_CLUSTER_CALL = RSIM_CLUSTER_CALL;
        RC_RSIM_POSITION_CALL = RSIM_POSITION_CALL;
        RC_RSIM_EFFECT_CALL = RSIM_EFFECT_CALL;
        WORLD_KEY_NONE = WORLD_KEY_NONE;
        RC_SHAPE_UPDATE_CALL = SHAPE_UPDATE_CALL;
        RC_SHAPE_INTERVAL_CALL = SHAPE_INTERVAL_CALL;
        RC_SOUND_CALL = SOUND_CALL;
        RC_SHAPE_KEYS = SHAPE_KEYS;
        RC_SHAPE_RNG_DOMAIN = SHAPE_RNG_DOMAIN;
        RC_XS_TARGET_CALL = XS_TARGET_CALL;
        RC_XS_EXTERNAL_CALL = XS_EXTERNAL_CALL;
        RC_XS_DISTANCE_CALL = XS_DISTANCE_CALL;
        RC_PROBE_CALL = PROBE_CALL;
        RC_PROBE_SITES = PROBE_SITES;
        RC_HWROW_CALL = HWROW_CALL;
        RC_HWROW_RING = HWROW_RING;
        RC_HIGHWAY_ROWS = row_group::HIGHWAY_ROWS;
        RC_MINING = row_group::MINING;
        RC_XS = row_group::XS;
    }
    layouts {
        type rc_effect_row_t = EffectRow { tick: tick, key: key, time: time, now: now, word: word, delay: delay, deferred: deferred, klass: klass, unreadable: unreadable };
        type rc_pose_entry = PoseEntry { object: object, id: id, n: n, chain: chain, m: m };
        type rc_pose_copy = PoseCopy { time: time, tick: tick, count: count, e: e };
        type rc_pick_row_t = PickRow { tick: tick, key: key, runtime: runtime, site: site, a: a, b: b, pend: pend, two: two, mover: mover, has_pos: has_pos, has_ab: has_ab, pos: pos };
    }
}

/// A pointer C handed over, as an address.
fn address(pointer: Opaque) -> Address {
    Address::new(pointer.value())
}

/// A policy row's extra from C's two optional arrays: the position (three floats) first, as C's row takes both.
fn extra_of(pos: *const f32, ab: *const u32) -> Extra {
    match (x4::c::refer(pos.cast::<[f32; 3]>()), x4::c::refer(ab.cast::<[u32; 3]>())) {
        (Some(pos), Some(ab)) => Extra::Both(*pos, *ab),
        (Some(pos), None) => Extra::Position(*pos),
        (None, Some(ab)) => Extra::Counters(*ab),
        (None, None) => Extra::None,
    }
}

/// A PosRot C handed over (sixteen floats, C's plain read).
fn load_pose(pose: *const f32) -> [f32; 16] {
    Address::new(pose as usize).load_plain::<[f32; 16]>()
}

/// A PosRot into C's out (sixteen floats, C's plain write).
fn store_pose(out: *mut f32, pose: [f32; 16]) {
    Address::new(out as usize).store_plain(pose);
}

/// X4's GetTransformRelativeTo of `object` in `ancestor` at `time` into `out` (the test's stand-in first; C's call in
/// rc_gtr_x4 with a 0 last argument).
pub fn call_native_gtr(object: Address, out: &mut [f32; 16], time: f64, ancestor: Address) {
    let native: GtrFn = STATE.gtr_native.get().unwrap_or_else(|| {
        x4::image::address(component::function::TRANSFORM_RELATIVE_TO.rva)
            .as_c_fn()
            .expect("GetTransformRelativeTo")
    });
    native(Opaque::of_value(object.value()), out.as_mut_ptr(), time, Opaque::of_value(ancestor.value()), 0);
}

/// X4's Sector (stub 57) or Cluster (stub 58) of `object` into `out` (the test's stand-in first).
pub fn call_native_ancestor(which: Which, object: Opaque, out: Address, itself: u8) -> Address {
    let (slot, call) = match which {
        Which::Sector => (0, RSIM_SECTOR_CALL),
        Which::Cluster => (1, RSIM_CLUSTER_CALL),
    };
    let native: RsimAncestorFn = STATE.rsim_ancestor_native.at(slot).unwrap_or_else(|| {
        call_target(call).as_c_fn().expect("rc_calls[RC_RSIM_SECTOR_CALL / RC_RSIM_CLUSTER_CALL]")
    });
    Address::new(native(object, out.as_c().cast(), itself) as usize)
}

/// X4's position of the region pass's view point in `cluster` into `out` (the test's stand-in first; stub 59).
pub fn call_native_position(unused: Opaque, out: Address, cluster: Address) -> Address {
    let native = position_native();
    Address::new(native(unused, out.as_c().cast(), Opaque::of_value(cluster.value())) as usize)
}

/// The same into our own aligned buffer (the cached answer the simulation's is compared with).
pub fn call_native_position_local(unused: Opaque, cached: &mut Position, cluster: Address) {
    let native = position_native();
    native(unused, cached.v.as_mut_ptr(), Opaque::of_value(cluster.value()));
}

/// The position ask: the test's stand-in, else X4's behind stub 59.
fn position_native() -> RsimPositionFn {
    STATE.rsim_position_native.get().unwrap_or_else(|| {
        call_target(RSIM_POSITION_CALL).as_c_fn().expect("rc_calls[RC_RSIM_POSITION_CALL]")
    })
}

/// X4's squared distance of `object` to `point` in `space` (the test's stand-in first; stub 67).
pub fn call_native_distance(
    object: Address,
    point: Address,
    space: Address,
    flag: u32,
    e: u64,
    f: f32,
) -> f32 {
    let native: RsimDistanceFn = STATE
        .rsim_distance_native
        .get()
        .unwrap_or_else(|| call_target(RSIM_EFFECT_CALL).as_c_fn().expect("rc_calls[RC_RSIM_EFFECT_CALL]"));
    let of = |a: Address| Opaque::of_value(a.value());
    native(of(object), point.as_c().cast(), of(space), flag, e, f)
}

/// The tests' game time for the highway frames (C's rc_hw_now_test), None when not set.
pub fn now_test() -> Option<f64> {
    let at = Address::new(STATE.hw_now_test.get() as usize);
    if at.is_null() { None } else { Some(at.load_plain::<f64>()) }
}

/// A controller's pose at `now` into `pose` through its vtable slot 6 `pose_at` (C's raw call, last argument 1).
pub fn call_pose_at(pose_at: Address, controller: Address, pose: &mut PoseBuffer, now: f64) {
    let native: PoseAtFn = pose_at.as_c_fn().expect("the controller's pose function");
    native(Opaque::of_value(controller.value()), pose.m.as_mut_ptr(), now, 1);
}

/// X4's spline parameter setter of `highway` to `t`: the test's stand-in first, else the function behind stub
/// `call`, or 0x5f7a50 itself without one (the highway frames' direct call).
pub fn call_hw_set(call: Option<u32>, highway: Address, t: f32) {
    let native: HwSetFn = STATE.hw_set_native.get().unwrap_or_else(|| match call {
        Some(call) => call_target(call).as_c_fn().expect("rc_calls[RC_HWROW_CALL + k]"),
        None => x4::image::address(x4::data::highway::proposed::function::SET_SPLINE_PARAMETER_5F7A50.rva)
            .as_c_fn()
            .expect("x4_highway_set_spline_parameter 0x5f7a50"),
    });
    native(Opaque::of_value(highway.value()), t);
}

/// X4's GetOffset of Highway::vfunc674 (the test's stand-in first; stub 36).
pub fn call_hw_offset(camera: Opaque, out: Address, time: f64, highway: Address) -> Opaque {
    let native: ProbeOffsetFn = STATE
        .hw_offset_native
        .get()
        .unwrap_or_else(|| call_target(HWROW_CALL).as_c_fn().expect("rc_calls[RC_HWROW_CALL]"));
    native(camera, out.as_c().cast(), time, Opaque::of_value(highway.value()))
}

/// An anchor walk hook's call at probe site `k`, its out pointer as an address and back.
fn probe_walk(k: u32, unused: Opaque, out: *mut Opaque) -> *mut Opaque {
    out_c(camera_probes_count::walk(k, unused, Address::new(out as usize)))
}

/// X4's soft target getter of `ship` into `out` (the test's stand-in first; stub 35). Returns its answer.
pub fn call_xs_target(ship: Address, out: Address) -> Address {
    let native: XsTargetFn = STATE
        .xs_target_native
        .get()
        .unwrap_or_else(|| call_target(XS_TARGET_CALL).as_c_fn().expect("rc_calls[RC_XS_TARGET_CALL]"));
    Address::new(native(Opaque::of_value(ship.value()), out_c(out)) as usize)
}

/// X4's IsExternalViewActive (the test's stand-in first; stub 20), its byte as X4 gives it.
pub fn call_xs_external() -> c_char {
    let native: XsExternalFn = STATE
        .xs_external_native
        .get()
        .unwrap_or_else(|| call_target(XS_EXTERNAL_CALL).as_c_fn().expect("rc_calls[RC_XS_EXTERNAL_CALL]"));
    native()
}

/// X4's GetCachedDistanceSqToCamera of `ship` (the test's stand-in first; stub 21).
pub fn call_xs_distance(ship: Address) -> f32 {
    let native: XsDistanceFn = STATE
        .xs_distance_native
        .get()
        .unwrap_or_else(|| call_target(XS_DISTANCE_CALL).as_c_fn().expect("rc_calls[RC_XS_DISTANCE_CALL]"));
    native(Opaque::of_value(ship.value()))
}

/// X4's Crystal pass camera distance of `object` (the test's stand-in first; stub `call`).
pub fn call_probe_distance(call: u32, object: Address, camera: Opaque) -> f32 {
    let native: ProbeDistanceFn = STATE
        .probe_distance_native
        .get()
        .unwrap_or_else(|| call_target(call).as_c_fn().expect("rc_calls[RC_PROBE_CALL]"));
    native(Opaque::of_value(object.value()), camera)
}

/// X4's anchor walk behind stub `call` (the test's stand-in first). Returns its answer.
pub fn call_probe_walk(call: u32, unused: Opaque, out: Address) -> Address {
    let native: ProbeWalkFn = STATE
        .probe_walk_native
        .get()
        .unwrap_or_else(|| call_target(call).as_c_fn().expect("rc_calls[RC_PROBE_CALL + k] (walk)"));
    Address::new(native(unused, out_c(out)) as usize)
}

/// X4's booster vector call behind stub `call` (the test's stand-in first).
pub fn call_probe_vector(call: u32, a: Opaque, out: Address, camera: Opaque) -> Opaque {
    let native: ProbeVectorFn = STATE
        .probe_vector_native
        .get()
        .unwrap_or_else(|| call_target(call).as_c_fn().expect("rc_calls[RC_PROBE_CALL + k] (booster)"));
    native(a, out.as_c().cast(), camera)
}

/// X4's GetOffset behind stub `call` (the test's stand-in first).
pub fn call_probe_offset(call: u32, camera: Opaque, out: Address, time: f64, frame: Opaque) -> Opaque {
    let native: ProbeOffsetFn = STATE
        .probe_offset_native
        .get()
        .unwrap_or_else(|| call_target(call).as_c_fn().expect("rc_calls[RC_PROBE_CALL + 12]"));
    native(camera, out.as_c().cast(), time, frame)
}

/// An answered out pointer back to C.
fn out_c(out: Address) -> *mut Opaque {
    out.as_c().cast()
}

/// A scene call (6, 7, 9, 10) with its answer.
fn scene(call: u32, unused: Opaque, out: *mut Opaque, answer: SceneAnswer) -> *mut Opaque {
    out_c(standin_answers_get::scene_ancestor(call, unused, Address::new(out as usize), answer))
}

/// X4's answer of an (unused, out) call behind stub `call` (C's native of calls 0, 1, 4, 5, 6, 7, 9, 10).
pub fn call_native_out(call: u32, unused: Opaque, out: Address) -> Address {
    let native: extern "C" fn(Opaque, *mut Opaque) -> *mut Opaque =
        call_target(call).as_c_fn().expect("rc_calls[call].target");
    Address::new(native(unused, out.as_c().cast()) as usize)
}

/// X4's active camera behind stub `call` (2 or 8; no arguments).
pub fn call_native_active(call: u32) -> Address {
    let native: extern "C" fn() -> Opaque = call_target(call).as_c_fn().expect("rc_calls[call].target");
    address(native())
}

/// SetParent's camera context events as X4 posts them (the test's stand-in first; C's native of call 11).
pub fn call_native_context(camera: Address, old_parent: Opaque, new_parent: Opaque) {
    let target = if context_test().is_null() {
        call_target(standin_answers_get::CONTEXT_CALL)
    } else {
        context_test()
    };
    let native: extern "C" fn(Opaque, Opaque, Opaque) = target.as_c_fn().expect("rc_calls[RC_CONTEXT_CALL]");
    native(Opaque::of_value(camera.value()), old_parent, new_parent);
}

/// X4's effect camera (the test's stand-in first; C's native of call 56).
pub fn call_native_effect(unused: Opaque, out: Address, frame: Address, owner: Address) -> Address {
    let native: EffectFn = STATE.effect_native.get().unwrap_or_else(|| {
        call_target(EFFECT_CAMERA_CALL).as_c_fn().expect("rc_calls[RC_EFFECT_CAMERA_CALL]")
    });
    let of = |a: Address| Opaque::of_value(a.value());
    address(native(unused, of(out), of(frame), of(owner)))
}

/// X4's GetOffset(camera, posrot) (the test's stand-in first): the camera's offset into posrot's translation.
pub fn call_native_get_offset(camera: Address, posrot: &mut [u8; 0x40]) {
    let native: GetOffsetFn =
        STATE.get_offset_native.get().unwrap_or_else(|| get_offset_x4().as_c_fn().expect("RC_GET_OFFSET"));
    native(Opaque::of_value(camera.value()), Opaque::of_value(posrot.as_mut_ptr() as usize));
}

/// X4's IsClass of `object` for `class` through the function its vtable gave (C's call of rc_is_class_fn).
pub fn class_test(is_class: IsClassByte, object: Address, class: u32) -> bool {
    is_class(object.as_c().cast(), class as c_int) != 0
}

/// The pass's zone test as X4 makes it (the test's stand-in first; C's native of call 12).
pub fn call_native_zone_test(component: Address, out: Address, camera: Address) {
    let native: ZoneTestFn = STATE
        .zone_test_native
        .get()
        .unwrap_or_else(|| call_target(call::ZONE_TEST).as_c_fn().expect("rc_calls[RC_ZONE_TEST_CALL]"));
    native(Opaque::of_value(component.value()), out.as_c().cast(), Opaque::of_value(camera.value()));
}

/// The lane builder's camera as X4 answers it (the test's stand-in first; C's native of call 13).
pub fn call_native_lane_camera(camera: Address, out: Address, frame_zone: Address) -> Address {
    let native: LaneCameraFn = STATE
        .lane_camera_native
        .get()
        .unwrap_or_else(|| call_target(call::LANE_CAMERA).as_c_fn().expect("rc_calls[RC_LANE_CAMERA_CALL]"));
    let answer =
        native(Opaque::of_value(camera.value()), out.as_c().cast(), Opaque::of_value(frame_zone.value()));
    address(answer)
}

/// X4's switch-on of a traffic object behind stub `stub` (the test's stand-in first).
pub fn call_native_activate(stub: u32, traffic: Address) {
    let native: ActivateFn = STATE
        .activate_native
        .get()
        .unwrap_or_else(|| call_target(stub).as_c_fn().expect("rc_calls[RC_ACTIVATE_CALL..]"));
    native(Opaque::of_value(traffic.value()));
}

/// X4's collection of a lane build's objects (the test's stand-in first; C's native of call 17).
pub fn call_native_collect(traffic: Address, vector: Address) -> Address {
    let native: CollectFn = STATE
        .collect_native
        .get()
        .unwrap_or_else(|| call_target(call::COLLECT).as_c_fn().expect("rc_calls[RC_COLLECT_CALL]"));
    address(native(Opaque::of_value(traffic.value()), vector.as_c().cast()))
}

/// The mirrored X4 offsets have no C macro (C writes them as numbers): pinned here against the layout C uses.
const _: () =
    assert!(CAMERA_IN_MANAGER == 0xb0 && PLAYER_IN_UNIVERSE == 0x230 && CAMERA_IN_UNIVERSE == 0x3d0);

/// X4's FloatState(word, range) on a word of ours (C's `native(&word, range)`): the draw; the word stepped in place.
pub fn call_float_state(native: RandFn, word: &mut u64, range: f32) -> f32 {
    native((word as *mut u64).cast(), range)
}

/// A shape's bounds through its vtable slot 3 (plain loads, an unchecked call, as C's): the box X4 answered.
pub fn call_native_bounds(shape: Address, buffer: &mut BoundsBuffer) -> Address {
    let vtable = Address::new(shape.load_plain::<usize>());
    let bounds: BoundsFn = Address::new(vtable.offset(SHAPE_BOUNDS_SLOT * 8).load_plain::<usize>())
        .as_c_fn()
        .expect("shape bounds (vtable slot 3)");
    Address::new(bounds(Opaque::of_value(shape.value()), buffer.v.as_mut_ptr()) as usize)
}

/// A shape's bounds function's vtable slot (byte 0x18; no fact names it).
const SHAPE_BOUNDS_SLOT: usize = 3;
