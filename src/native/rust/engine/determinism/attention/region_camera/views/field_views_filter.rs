//! field_fill 'views' in Field::vfunc10 (C's rc_fv_highway_zone, rc_fv_offset (stub 60), rc_fv_gtr (stub 61)): X4
//! keeps a field object only near the camera's offset, so objects filled for another view point went at the next
//! Region::Move. The camera's offset is kept for the loop (far away when view point 1 is in a highway); an object
//! near another latched view point in its cluster, outside a highway, gets the camera's offset as its position, so
//! X4's own test keeps it. Simulation thread of Field::vfunc10 (rc_fv_thread; another thread's calls are counted).
#![allow(clippy::neg_cmp_op_on_partial_ord)] // C's `!(factor > 0)` takes a NaN as unset
use x4::c::Opaque;
use x4::data::{class_id, field};
use x4::{Address, Ordering, image, os};

use super::super::ancestors_find::ancestor;
use super::super::c_api::{call_target, stub_count, view_count, view_latched};
use super::super::fill::field_objects_apply::radius_sq;
use super::super::fill::view_points_get::view_point;
use super::super::standin_answers_get::is_class;
use super::super::state::{GtrFn, ProbeOffsetFn, STATE};
use super::super::transform_get::{thread_time, transform_in};
use super::super::types::{FV_FAR, FV_GTR_CALL, FV_OFFSET_CALL, STANDINS};
use super::ZONE;

/// The zone of the first latched view point (slot order) outside a highway; NULL if none.
pub fn highway_zone() -> Address {
    let mut i = 1;
    while i < view_count() && (i as usize) < STANDINS {
        let p = view_point(i);
        i += 1;
        let zone = if p.is_null() { Address::NULL } else { ancestor(p, ZONE) };
        if !zone.is_null() && !is_class(zone, class_id::proposed::HIGHWAY) {
            return zone;
        }
    }
    Address::NULL
}

/// Stub 60 (0xedc629): Camera::GetOffset 0x97a300 passed through; on the Field::vfunc10 thread with 'views' its
/// answer (far away in a highway) is kept as the camera's offset.
pub fn offset(camera: Opaque, out: Address, time: f64, zone: Opaque) -> Opaque {
    stub_count(FV_OFFSET_CALL);
    let native: ProbeOffsetFn = STATE
        .fv_offset_native
        .get()
        .unwrap_or_else(|| call_target(FV_OFFSET_CALL).as_c_fn().expect("rc_calls[RC_FV_OFFSET_CALL]"));
    let answer = native(camera, out.as_c().cast(), time, zone);
    if STATE.fill_views.get() != 0 && STATE.fv_thread.get() == os::thread_id() {
        if STATE.fv_highway.get() != 0 {
            out.store_plain([FV_FAR; 3]);
            STATE.fv_highways.fetch_add(1, Ordering::SeqCst);
        }
        STATE.fv_camera.set(out.load_plain::<[f32; 4]>());
    }
    answer
}

/// Stub 61 (0xedc734): GetTransformRelativeTo 0x3db8a0 at the thread's time (the stub put the field where X4's
/// time was); an object kept for another view point gets the camera's offset.
pub fn gtr(object: Address, out: Address, field: Address, zone: Address, flag: u8) -> Address {
    stub_count(FV_GTR_CALL);
    let now = thread_time();
    let native: GtrFn = STATE
        .gtr_native
        .get()
        .unwrap_or_else(|| call_target(FV_GTR_CALL).as_c_fn().expect("rc_calls[RC_FV_GTR_CALL]"));
    let of = |a: Address| Opaque::of_value(a.value());
    native(of(object), out.as_c().cast(), now, of(zone), flag);
    if STATE.fill_views.get() == 0
        || object.is_null()
        || field.is_null()
        || zone.is_null()
        || view_latched() == 0
    {
        return out;
    }
    if STATE.fv_thread.get() != os::thread_id() {
        STATE.fv_foreign.fetch_add(1, Ordering::SeqCst);
        return out;
    }
    let mut factor = STATE.fv_factor_test.get();
    if !(factor > 0.0) {
        match image::address(field::global::KEEP_RADIUS_FACTOR.rva).read::<f32>() {
            Some(value) => factor = value,
            None => return out,
        }
    }
    let limit = radius_sq(field) * factor;
    let camera = STATE.fv_camera.get();
    let o = out.load_plain::<[f32; 3]>();
    let (dx, dy, dz) = (o[0] - camera[0], o[1] - camera[1], o[2] - camera[2]);
    if dx * dx + dy * dy + dz * dz <= limit {
        return out; // X4 keeps it
    }
    let cluster = ancestor(object, class_id::proposed::CLUSTER);
    if cluster.is_null() {
        return out;
    }
    let mut a: Option<[f32; 16]> = None;
    let mut i = 1;
    while i < view_count() && (i as usize) < STANDINS {
        let p = view_point(i);
        i += 1;
        let pz = if p.is_null() { Address::NULL } else { ancestor(p, ZONE) };
        if pz.is_null()
            || is_class(pz, class_id::proposed::HIGHWAY)
            || ancestor(p, class_id::proposed::CLUSTER) != cluster
        {
            continue;
        }
        let a = *a.get_or_insert_with(|| transform_in(object, now, cluster).m);
        let b = transform_in(p, now, cluster).m;
        let (dx, dy, dz) = (a[0] - b[0], a[1] - b[1], a[2] - b[2]);
        if dx * dx + dy * dy + dz * dz <= limit {
            out.store_plain(camera);
            STATE.fv_keeps.fetch_add(1, Ordering::SeqCst);
            return out;
        }
    }
    out
}
