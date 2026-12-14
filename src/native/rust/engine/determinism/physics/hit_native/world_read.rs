//! Shared simulation state for the hit rules. Display prediction must never enter validation.
use x4::data::{bullet, component};
use x4::{Address, float, math, mem};

use super::super::hit_claims::{Projectile, Target};
use super::types::{BEAM, Context, KEYED, PIERCE, RADIUS_MM};
use super::{access_read, c_api, identities_find};

/// Compute speed with a double multiply for each component and left-to-right accumulation.
fn speed(v: &[f32]) -> f64 {
    let [x, y, z] = [f64::from(v[0]), f64::from(v[1]), f64::from(v[2])];
    math::sqrt(x * x + y * y + z * z)
}

/// Validate the original identity and single-hit limit, then return an integer snapshot for this tick.
pub fn projectile(context: &Context, key: u64, out: &mut Projectile) -> Option<()> {
    let entry = identities_find::by_key(key);
    context.bullet.set(Address::NULL);
    let entry = entry?;
    if entry.fields().flags.get() & KEYED == 0
        || access_read::find(entry.fields().runtime.get()) != entry.fields().object.get()
        || !access_read::vtable_is(entry.fields().object.get(), bullet::global::VTABLE.rva)
    {
        return None;
    }
    let hits = entry.fields().object.get().offset(bullet::HITS).read::<u32>()?;
    let (flags, limit) = access_read::flags(entry.fields().object.get())?;
    if flags & (BEAM | PIERCE) != 0 || (limit != 0 && hits >= limit) {
        return None;
    }
    let (position, velocity) = access_read::motion(entry.fields().object.get(), context.now)?;
    let zone = entry.fields().object.get().offset(component::PARENT.offset).read::<Address>()?;
    let mut weapon = Address::NULL;
    mem::read_into(entry.fields().object.get().offset(bullet::SOURCE_WEAPON).as_c(), &mut weapon);
    let slot = access_read::slot_of(weapon);
    out.shooter = if slot != 0 { access_read::saved(slot) } else { entry.fields().shooter.get() };
    let magnitude = speed(&velocity);
    let mut forward = [0.0; 3];
    for i in 0..3 {
        out.position[i] = math::llround(f64::from(position[i]) * 1000.0);
        out.velocity[i] = math::llround(f64::from(velocity[i]) * 1000.0 * c_api::dt());
        if magnitude > 0.0 {
            forward[i] = (f64::from(velocity[i]) / magnitude) as f32;
        }
    }
    context.forward.set(forward);
    context.bullet.set(entry.fields().object.get());
    context.zone.set(zone);
    Some(())
}

/// Require the same zone and finite frame. The first velocity lane holds the entire motion bound.
pub fn target(context: &Context, id: u64, out: &mut Target) -> Option<()> {
    context.target.set(Address::NULL);
    let object = access_read::find(access_read::runtime_of(id));
    let bank = access_read::bank(object)?;
    if object.offset(component::PARENT.offset).read::<Address>()? != context.zone.get() {
        return None;
    }
    let magnitude = speed(&bank[16..19]);
    if !magnitude.is_finite() {
        return None;
    }
    for i in 0..3 {
        if !bank[i].is_finite() {
            return None;
        }
        out.position[i] = math::llround(f64::from(bank[i]) * 1000.0);
        out.velocity[i] = 0;
        for j in 0..3 {
            let value = bank[4 * (i + 1) + j];
            if !value.is_finite() || value.abs() > 1.01 {
                return None;
            }
            out.rows[3 * i + j] = math::lrint(f64::from(value) * 1073741824.0);
        }
    }
    out.velocity[0] = float::to_i64_c(math::ceil(magnitude * 1000.0 * c_api::dt() * 1.7320508075688772));
    out.radius = RADIUS_MM;
    context.target.set(object);
    Some(())
}
