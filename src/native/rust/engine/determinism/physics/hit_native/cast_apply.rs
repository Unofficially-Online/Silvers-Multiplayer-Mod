//! UpdateFlight casts. Only the first cast writes into X4's frame. The owner's second cast uses scratch.
use x4::data::ray_cast_result::proposed::{COMPONENT, FRACTION};
use x4::{Address, gate};

use super::c_api::{self, ProjectileRef};
use super::owner_read::View;
use super::types::{CLAIMED, KEYED, RANGE};
use super::{access_read, claims_encode, geometry_compute, identities_find, owner_read, x4_needs};

/// The original call and its eleven opaque stack words survive both evaluations.
pub struct Cast {
    /// X4's CastRayClosest, resolved before checking whether the hook is live.
    pub original: x4_needs::Cast,
    /// Physics system supplied by UpdateFlight.
    pub system: Address,
    /// Unshifted start in the caller's frame.
    pub origin: Address,
    /// Direction and extent supplied by X4.
    pub ray: Address,
    /// Trailing parameters, forwarded without interpreting their types.
    pub tail: [usize; 11],
}

/// An independent result block with room for the original point, normal and component.
#[derive(Default)]
struct Scratch([u64; 8]);

impl Scratch {
    /// Read the component before the fraction, as in both local recasts.
    fn hit(&self) -> Option<Address> {
        let at = c_api::address_of(&self.0);
        let component = at.offset(COMPONENT).load_plain::<Address>();
        (at.offset(FRACTION).load_plain::<f32>() >= 0.0 && !component.is_null()).then_some(component)
    }

    /// The hit point in zone coordinates.
    fn point(&self) -> [f32; 3] {
        c_api::address_of(&self.0).load_plain()
    }
}

/// Hide a native hit on any present slot ship, independently of who owns this client.
fn suppress(result: Address, shooter: u32) {
    let fraction = result.offset(FRACTION).load_plain::<f32>();
    let hit = result.offset(COMPONENT).load_plain::<Address>();
    if fraction >= 0.0 && !hit.is_null() {
        if access_read::slot_of(hit) != 0 {
            result.offset(FRACTION).store_plain(-1.0_f32);
            result.offset(COMPONENT).store_plain(Address::NULL);
            c_api::count_suppressed_in();
        } else if shooter != 0 && access_read::ship_of(hit).is_some() {
            c_api::count_native_out();
        }
    }
}

impl Cast {
    /// Forward the exact stack tail, including arguments used only by the engine.
    fn call(&self, result: Address, origin: Address, ray: Address) -> usize {
        let [a, b, c, d, e, f, g, h, i, j, k] = self.tail;
        (self.original)(self.system, result, origin, ray, a, b, c, d, e, f, g, h, i, j, k)
    }

    /// Mark a fresh scratch block as a miss before X4 fills it.
    fn recast(&self, origin: &[f32; 4], ray: Address) -> Scratch {
        let mut scratch = Scratch::default();
        let result = c_api::address_mut(&mut scratch.0);
        result.offset(FRACTION).store_plain(-1.0_f32);
        self.call(result, c_api::address_of(origin), ray);
        scratch
    }

    /// Reject a distant or unordered ray before accessing the fourth lane of either vector.
    fn within_range(&self, body: &[f32; 24]) -> bool {
        let mut distance = 0.0;
        for (axis, position) in body[..3].iter().enumerate() {
            let delta = self.origin.offset(axis * size_of::<f32>()).load_plain::<f32>() - position;
            distance += delta * delta;
        }
        let ray = self.ray.load_plain::<[f32; 3]>();
        let reach = RANGE + ray[0].abs() + ray[1].abs() + ray[2].abs();
        distance <= reach * reach
    }

    /// Test an incoming ray against the local owner's previous display, projected into its body.
    fn incoming(&self, view: &View, slot: u32) -> Option<(u64, [i16; 3])> {
        if !self.within_range(&view.body) {
            return None;
        }
        let mut origin = self.origin.load_plain::<[f32; 4]>();
        if let Some(display) = &view.display {
            origin = geometry_compute::rebase(display, &view.body, origin, false);
        }
        let mut ray = self.ray.load_plain::<[f32; 4]>();
        if let Some(display) = &view.display {
            ray = geometry_compute::rebase(display, &view.body, ray, true);
        }
        let scratch = self.recast(&origin, c_api::address_of(&ray));
        c_api::count_eval_in();
        if access_read::slot_of(scratch.hit()?) != slot {
            return None;
        }
        // The cast may have reentered the hook and changed the shared bank.
        let local = geometry_compute::local(&c_api::owner().body.get(), scratch.point());
        let point = geometry_compute::quantize(local)?;
        Some((c_api::saved(slot - 1), point))
    }

    /// Advance the shot by the input delay and recast with X4's original ray pointer.
    fn outgoing(&self, bullet: Address, own: Address) -> Option<(u64, [i16; 3])> {
        let (_, velocity) = access_read::motion(bullet, access_read::now())?;
        let shift = c_api::delay() as f32 * c_api::dt() as f32;
        let mut origin = self.origin.load_plain::<[f32; 4]>();
        for i in 0..3 {
            origin[i] += velocity[i] * shift;
        }
        let scratch = self.recast(&origin, self.ray);
        c_api::count_eval_out();
        let ship = access_read::ship_of(scratch.hit()?)?;
        if ship == own {
            return None;
        }
        let slot = access_read::slot_of(ship);
        if slot == 0 {
            return None;
        }
        let bank = access_read::bank(ship)?;
        let target = if c_api::renewed(slot - 1) != 0 {
            c_api::saved(slot - 1)
        } else {
            c_api::portable(access_read::runtime(ship))
        };
        let local = geometry_compute::local(&bank, scratch.point());
        if target == 0 {
            return None;
        }
        Some((target, geometry_compute::quantize(local)?))
    }

    /// Once evaluated successfully, a projectile stays claimed even if the queue was full.
    fn evaluate(&self, entry: ProjectileRef, bullet: Address, result: Address, tick: u64) {
        use super::super::hit_claims::{INCOMING, OUTGOING};
        if entry.fields().flags.get() & KEYED == 0 {
            return;
        }
        let shooter = entry.fields().shooter_slot.get();
        suppress(result, shooter);
        let Some(view) = owner_read::view(tick) else {
            return;
        };
        if entry.fields().flags.get() & CLAIMED != 0 {
            return;
        }
        let local = c_api::local_slot();
        let (kind, candidate) = if shooter != local {
            (INCOMING, self.incoming(&view, local))
        } else {
            (OUTGOING, self.outgoing(bullet, view.own))
        };
        if let Some((target, point)) = candidate {
            claims_encode::add(kind, bullet, entry.fields().key.get(), target, || point, tick);
            entry.fields().flags.set(entry.fields().flags.get() | CLAIMED);
        }
    }

    /// Forward foreign calls immediately and preserve the simulation cast's return word.
    pub fn execute(&self, result: Address) -> usize {
        if c_api::live() == 0 || !gate::on_frame_thread() || c_api::PAGE.get().is_null() {
            c_api::count_foreign();
            return self.call(result, self.origin, self.ray);
        }
        let bullet = c_api::PAGE.get().offset(super::sites_install::DATA).load_plain::<Address>();
        c_api::count_casts();
        let value = self.call(result, self.origin, self.ray);
        if !bullet.is_null() && !result.is_null() {
            let tick = gate::tick();
            if let Some(entry) = identities_find::identify(bullet, tick) {
                self.evaluate(entry, bullet, result, tick);
            }
        }
        value
    }
}
