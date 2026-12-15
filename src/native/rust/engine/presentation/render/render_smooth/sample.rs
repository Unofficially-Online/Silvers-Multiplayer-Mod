//! Snapshot simulation poses before the display layers run.
use x4::c::flag;
use x4::{Address, image, os};

use super::objects::Sample;
use super::state::{self, bump};
use super::types::{FAR, FAR_ZONE_M, ITEMS, NEAR, NEAR_PER, Pose, SHOT, ZONE, ZONES};
use super::{c_api as c, motion, view, x4_needs as x};

/// The camera's containing zone and that zone's transform in the sector.
struct Zone {
    /// Zone component.
    key: Address,
    /// Position in the copied table.
    index: u32,
    /// Parent sector or a successful null read.
    sector: Address,
    /// Transform in the sector.
    basis: Pose,
}

/// Keep a missing zone separate from a bad bank or pose.
enum Failure {
    /// Unusable bank or failed read.
    Read,
    /// No zone among the valid entries.
    NoZone,
}

/// A discontinuous step invalidates object history even if the camera did not change.
fn update_camera(camera: Address, zone: &Zone, now: Pose) {
    let cam = c::camera();
    let next_tick = c::tick.get().wrapping_add(1);
    let same = cam.valid.get() != 0
        && cam.zone.get() == zone.key
        && cam.camera.get() == camera
        && next_tick == c::issued();
    cam.moving.set(0);
    cam.turning.set(0);
    if same {
        let step = motion::step(&cam.sim.get(), &now);
        cam.dp.set(step.dp);
        cam.step_m.set(step.metres);
        cam.step_rad.set(step.radians);
        cam.moving.set(flag(step.moving));
        cam.turning.set(flag(step.turning));
    } else {
        cam.drawn_valid.set(0);
    }
    if next_tick != c::issued() {
        c::valid.set(0);
    }
    cam.sim.set(now);
    cam.camera.set(camera);
    cam.zone.set(zone.key);
    cam.zi.set(zone.index);
    cam.valid.set(1);
    cam.sector.set(motion::sector(now.t, &zone.basis));
}

/// Copy the table once and find the first zone past the anchor.
fn camera_zone() -> Result<Zone, Failure> {
    if image::base().is_null() {
        return Err(Failure::Read);
    }
    let bank = view::bank().filter(|&b| b <= 1).ok_or(Failure::Read)?;
    let table = view::table(bank).ok_or(Failure::Read)?;
    if c::sample_c(table.entries, c::bytes(), table.count as usize * x::ENTRY) == 0 {
        return Err(Failure::Read);
    }
    let index = (1..table.count as u32)
        .find(|&i| {
            let key = c::entry_key(i);
            !key.is_null() && c::is_zone(key) != 0
        })
        .ok_or(Failure::NoZone)?;
    let key = c::entry_key(index);
    c::bank.set(bank);
    bump(&c::samples);
    let mut raw = [0.0; 16];
    c::entry_pose(index, raw.as_mut_ptr());
    if c::finite(raw.as_ptr()) == 0 {
        return Err(Failure::Read);
    }
    let basis = view::transform(&view::pose(key).ok_or(Failure::Read)?);
    let sector = view::parent(key).ok_or(Failure::Read)?;
    let zone = Zone { key, index, sector, basis };
    update_camera(table.camera, &zone, view::transform(&raw));
    Ok(zone)
}

/// Recover a different parent zone only in the camera's sector.
fn other_zone(parent: Address, sector: Address) -> Option<Pose> {
    if parent.is_null() || sector.is_null() || view::parent(parent)? != sector {
        return None;
    }
    Some(view::transform(&view::pose(parent)?))
}

/// Shots have no position in the child vector. Visit their notes first.
fn shots(sample: &mut Sample, zone: &Zone) {
    let mut i = 0;
    while i < c::note_count() {
        let object = c::note_at(i);
        i += 1;
        let Some(id) = view::read(object.offset(x::ID)) else { continue };
        if c::live(id) != object || c::vtable(object) != x::SHOT_VTABLE {
            continue;
        }
        let Some(parent) = view::parent(object) else { continue };
        let basis = if parent == zone.key {
            zone.basis
        } else if let Some(other) = other_zone(parent, zone.sector) {
            other
        } else {
            bump(&c::shots_out);
            continue;
        };
        sample.add(object, Address::NULL, SHOT, Some(&basis));
    }
}

/// Walk validated zones, treating direct sector objects as far objects.
fn sector(sample: &mut Sample, zone: &Zone) {
    if zone.sector.is_null() {
        return;
    }
    let Some(children) = view::children(zone.sector, ZONES) else { return };
    for child in children {
        if child.is_null() || view::parent(child) != Some(zone.sector) {
            continue;
        }
        let local = child == zone.key;
        if !local && c::is_zone(child) == 0 {
            let mut identity = Pose::default();
            c::identity(&mut identity);
            sample.add(child, zone.sector, FAR, Some(&identity));
            continue;
        }
        let Some(raw) = view::pose(child) else { continue };
        let basis = view::transform(&raw);
        bump(&c::zones_seen);
        if !local && motion::distance2(basis.t, c::camera().sector.get()) > FAR_ZONE_M * FAR_ZONE_M {
            bump(&c::zones_far);
            continue;
        }
        if let Some(members) = view::children(child, ITEMS as usize) {
            for object in members {
                sample.add(object, child, if local { ZONE } else { FAR }, Some(&basis));
            }
        }
    }
}

/// Objects below the camera's zone have no sector distance.
fn nearby(sample: &mut Sample, zone: &Zone) {
    for i in 1..zone.index {
        let key = c::entry_key(i);
        if !key.is_null()
            && let Some(children) = view::children(key, NEAR_PER)
        {
            for object in children {
                sample.add(object, key, NEAR, None);
            }
        }
    }
}

/// Sample once per step, before the shot sampler and any layer writes.
pub fn take() {
    if c::armed.get() == 0 || c::active() == 0 || c::frame_open() != 0 {
        return;
    }
    let start = os::performance_counter();
    let zone = match camera_zone() {
        Ok(zone) => zone,
        Err(failure) => {
            state::reset();
            match failure {
                Failure::Read => bump(&c::sample_fail),
                Failure::NoZone => bump(&c::no_zone),
            }
            return;
        }
    };
    let mut sample = Sample::begin();
    shots(&mut sample, &zone);
    sector(&mut sample, &zone);
    nearby(&mut sample, &zone);
    sample.publish();
    state::elapsed(start, &c::sample_us, &c::sample_us_sum, &c::sample_us_max);
}
