//! The hook in HoloMap's vtable slot 915: X4's preparation on a step frame, nothing on a frame drawn between two
//! steps. A step frame is the first preparation of that holo map at a new gate tick (the midstep replays slot 10
//! with the tick one lower, render-only frames keep it), or the first after FLOOR_MS.
use core::sync::atomic::Ordering::Relaxed;

use x4::c::Opaque;
use x4::{Address, gate, image, os};

use super::state::{Kind, STATE};
use super::types::{FLOOR_MS, MODE_ALL, MODE_OFF};
use super::x4_needs::{BEHAVIOR, CAMERA_CONTROLLER, MAP_CONTROLLER_VT, PREPARE};

/// X4's preparation: (holomap, camera).
pub type Prepare = extern "C" fn(Opaque, Opaque);

/// The 9.00 RVA of the vtable of the object at `object` (0: null or unreadable).
fn vt_of(object: usize) -> u32 {
    if object == 0 {
        return 0;
    }
    match Address::new(object).read::<usize>() {
        Some(vt) if vt != 0 => image::r(vt as *const u8),
        _ => 0,
    }
}

/// The camera belongs to a map menu (its movement controller is a HoloMapCameraMovementController).
fn map_camera(camera: Opaque) -> bool {
    let controller = Address::new(camera.value()).offset(CAMERA_CONTROLLER).read::<usize>().unwrap_or(0);
    vt_of(controller) == MAP_CONTROLLER_VT
}

/// The counters of the holo map's behaviour kind (the first free entry claims it; None when all are taken).
fn kind_of(holomap: Opaque) -> Option<&'static Kind> {
    let behavior = Address::new(holomap.value()).offset(BEHAVIOR).read::<usize>().unwrap_or(0);
    let vt = vt_of(behavior);
    for kind in &STATE.kinds {
        let now = kind.vt.load(Relaxed);
        if now == vt {
            return Some(kind);
        }
        if now == 0 && kind.vt.compare_exchange(0, vt, Relaxed, Relaxed).is_ok() {
            return Some(kind);
        }
    }
    None
}

/// The table entry of `holomap` (claimed if new; None when the table is full).
fn map_of(holomap: Opaque) -> Option<&'static super::state::Map> {
    let at = holomap.value() as u64;
    let mut free = None;
    for map in &STATE.maps {
        let now = map.at.load(Relaxed);
        if now == at {
            return Some(map);
        }
        if now == 0 && free.is_none() {
            free = Some(map);
        }
    }
    let map = free?;
    map.at.compare_exchange(0, at, Relaxed, Relaxed).ok().map(|_| map)
}

/// The hook: skip on an in-between frame, else X4's preparation, timed.
pub extern "C" fn prepare(holomap: Opaque, camera: Opaque) {
    let original = PREPARE.as_c_fn::<Prepare>();
    let mode = STATE.mode.load(Relaxed);
    let kind = kind_of(holomap);
    if mode == MODE_OFF || !gate::active() || gate::boot_phase() != 3 || holomap.is_null() || camera.is_null()
    {
        run(original, holomap, camera, kind);
        return;
    }
    if mode != MODE_ALL && map_camera(camera) {
        STATE.map_kept.fetch_add(1, Relaxed);
        run(original, holomap, camera, kind);
        return;
    }
    let Some(map) = map_of(holomap) else {
        STATE.untracked.fetch_add(1, Relaxed);
        run(original, holomap, camera, kind);
        return;
    };
    let tick = gate::tick();
    let now = os::performance_counter();
    let floor = STATE.per_ms.load(Relaxed).saturating_mul(FLOOR_MS);
    let seen = map.qpc.load(Relaxed);
    if seen != 0 && map.tick.load(Relaxed) == tick {
        if now.wrapping_sub(seen) < floor {
            if let Some(kind) = kind {
                kind.skipped.fetch_add(1, Relaxed);
            }
            return;
        }
        STATE.floor.fetch_add(1, Relaxed);
    }
    map.tick.store(tick, Relaxed);
    map.qpc.store(now, Relaxed);
    run(original, holomap, camera, kind);
}

/// X4's preparation, counted and timed under its behaviour kind.
fn run(original: Prepare, holomap: Opaque, camera: Opaque, kind: Option<&'static Kind>) {
    let begin = os::performance_counter();
    original(holomap, camera);
    if let Some(kind) = kind {
        kind.drawn.fetch_add(1, Relaxed);
        kind.ticks.fetch_add(os::performance_counter().wrapping_sub(begin) as u64, Relaxed);
    }
}

/// Forget every tracked holo map (a closed menu's address may be reused): at the install and the restore.
pub fn forget() {
    for map in &STATE.maps {
        map.at.store(0, Relaxed);
        map.tick.store(0, Relaxed);
        map.qpc.store(0, Relaxed);
    }
}
