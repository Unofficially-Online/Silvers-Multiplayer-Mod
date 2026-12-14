//! Projectile lookup is by runtime ID. Occupancy and eviction decisions must agree across processes.
use x4::data::{bullet, component};
use x4::{Address, image, lockstep};

use super::access_read;
use super::c_api::{self, ProjectileRef};
use super::types::*;

/// Pick an empty slot before reusing the first strictly expired entry from a full probe chain.
pub fn lookup(object: Address, runtime: u64, insert: bool, tick: u64) -> Option<ProjectileRef> {
    let home = lockstep::mix(runtime) as usize & (TABLE - 1);
    let mut victim = None;
    for n in 0..PROBES {
        let entry = c_api::entry((home + n) & (TABLE - 1));
        let fields = entry.fields();
        if fields.object.get() == object && fields.runtime.get() == runtime {
            return Some(entry);
        }
        if fields.object.get().is_null() {
            if !insert {
                return None;
            }
            victim = Some(entry);
            break;
        }
        if insert && victim.is_none() && fields.tick.get().wrapping_add(EVICT_TICKS) < tick {
            victim = Some(entry);
        }
    }
    let chosen = victim?;
    chosen.clear();
    chosen.fields().object.set(object);
    chosen.fields().runtime.set(runtime);
    chosen.fields().tick.set(tick);
    Some(chosen)
}

/// Allocate the next zero-based ordinal for one shooter, resetting the table on a tick change.
fn next_ordinal(shooter: u64, tick: u64) -> Option<u32> {
    if c_api::ORDINAL_TICK.get() != tick {
        c_api::clear_ordinals();
        c_api::ORDINAL_TICK.set(tick);
    }
    let home = lockstep::mix(shooter) as usize & (ORDINALS - 1);
    for n in 0..ORDINALS {
        let entry = c_api::ordinal((home + n) & (ORDINALS - 1));
        if entry.shooter.get() == 0 {
            entry.shooter.set(shooter);
        }
        if entry.shooter.get() == shooter {
            let value = entry.count.get();
            entry.count.set(value.wrapping_add(1));
            return (value != u32::MAX).then_some(value);
        }
    }
    None
}

/// Assign a key only to a mapped single-hit projectile with an available shooter ordinal.
fn classify(entry: ProjectileRef, object: Address, tick: u64) {
    let mut shooter = Address::NULL;
    let source = object.offset(bullet::SOURCE_WEAPON);
    let mut flags = if x4::mem::read_into(source.as_c(), &mut shooter) {
        access_read::flags(object).map_or(UNMAPPED, |(flags, _)| flags)
    } else {
        UNMAPPED
    };
    let portable = if shooter.is_null() { 0 } else { c_api::portable(access_read::runtime(shooter)) };
    entry.fields().shooter.set(portable);
    entry.fields().shooter_slot.set(access_read::slot_of(shooter));
    if entry.fields().shooter.get() == 0 {
        flags |= UNMAPPED;
    }
    if flags & (UNMAPPED | BEAM | PIERCE) == 0
        && let Some(ordinal) = next_ordinal(entry.fields().shooter.get(), tick)
    {
        entry.fields().ordinal.set(ordinal);
        entry.fields().key.set(c_api::projectile_key(tick, entry.fields().shooter.get(), ordinal));
        flags |= KEYED;
    }
    entry.fields().flags.set(flags);
    if flags & KEYED != 0 {
        c_api::count_keyed();
    } else {
        c_api::count_unkeyed();
    }
}

/// UpdateFlight supplies a live object. Its ID and vtable are deliberately plain reads.
pub fn identify(object: Address, tick: u64) -> Option<ProjectileRef> {
    let runtime = object.offset(component::RUNTIME_ID.offset).load_plain::<u64>();
    if runtime == 0 || object.load_plain::<Address>() != image::address(bullet::global::VTABLE.rva) {
        return None;
    }
    if let Some(entry) = lookup(object, runtime, false, tick) {
        return Some(entry);
    }
    let Some(entry) = lookup(object, runtime, true, tick) else {
        c_api::count_full();
        return None;
    };
    classify(entry, object, tick);
    Some(entry)
}

/// The first occupied entry with this portable key, independent of the runtime hash.
pub fn by_key(key: u64) -> Option<ProjectileRef> {
    if key == 0 {
        return None;
    }
    (0..TABLE).map(c_api::entry).find(|e| !e.fields().object.get().is_null() && e.fields().key.get() == key)
}
