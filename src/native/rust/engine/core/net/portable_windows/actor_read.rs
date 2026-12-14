//! Check one saved ship and resolve the runtime references in both of its physical banks.
use x4::Address;

use super::c_api::{self as c, Finder};
use super::types::{Actor, Banks, COVERAGE};
use super::{identity_set, x4_needs as game};

/// Preserve the mapped ID even when the inverse check rejects it.
fn reference(find: Finder, runtime: u64, saved: &mut u64) -> Option<()> {
    *saved = 0;
    if runtime == 0 {
        return Some(());
    }
    let object = game::lookup(find, runtime);
    if object.is_null() || game::runtime(object)? != runtime {
        return None;
    }
    *saved = c::world_lookup(runtime);
    (*saved != 0 && identity_set::lookup(*saved) == runtime).then_some(())
}

/// Require the same object through the import, map and both directions of world identity.
fn identity(i: usize, find: Finder, object: Address) -> Option<()> {
    if c::imports_for(i) != 1
        || object.is_null()
        || c::runtime(i) == 0
        || game::lookup(find, c::runtime(i)) != object
        || c::world_lookup(c::runtime(i)) != c::saved(i)
        || identity_set::lookup(c::saved(i)) != c::runtime(i)
        || game::runtime(object)? != c::runtime(i)
    {
        return None;
    }
    Some(())
}

/// The original slot selects the expected ship, irrespective of saved-ID ordering.
fn matches_fixture(i: usize, actor: &Actor) -> bool {
    let argon = c::slot(i) <= 6;
    let name = if argon { b"ship_arg_s_fighter_01_a_macro\0" } else { b"ship_xen_s_fighter_01_a_macro\0" };
    actor.macro_name.starts_with(name)
        && actor.owner.starts_with(if c::slot(i) <= 6 { b"argon\0" } else { b"xenon\0" })
}

/// A null parent leaves the parent field alone, a present parent needs the second lookup too.
fn parent(find: Finder, object: Address, out: &mut u64) -> Option<()> {
    let parent = game::parent(object)?;
    if !parent.is_null() {
        let runtime = game::runtime(parent)?;
        reference(find, runtime, out)?;
        if game::lookup(find, runtime) != parent {
            return None;
        }
    }
    Some(())
}

/// Visit the active bank first, keeping the stage of the first failed check.
pub fn read(i: usize, find: Finder, banks: &Banks, actor: &mut Actor) -> Option<()> {
    let object = c::object(i);
    c::failure_id.set(c::saved(i));
    c::stage(c"identity");
    identity(i, find, object)?;
    game::macro_name(object, &mut actor.macro_name)?;
    c::stage(c"true_owner");
    game::true_owner(object, &mut actor.owner)?;
    if !matches_fixture(i, actor) {
        return None;
    }
    actor.saved = c::saved(i);
    actor.fixture_slot = c::slot(i) as u16;
    actor.controller = 1;
    actor.kind = 1;
    actor.present = 1;
    actor.coverage = COVERAGE;

    c::stage(c"parent");
    parent(find, object, &mut actor.parent)?;
    c::stage(c"hull");
    if !game::hull(object, &mut actor.hull) || c::finite(actor.hull, 1) == 0 {
        return None;
    }
    c::stage(c"controller_lifetime");
    let slots = game::slots(object)?;
    c::stage(c"local_transform");
    for (selector, target) in [(banks.read, &mut actor.active), (banks.write, &mut actor.other)] {
        let refs = game::transform(slots, selector, target)?;
        for (runtime, saved) in refs.into_iter().zip(&mut target.refs) {
            reference(find, runtime, saved)?;
        }
    }
    c::stage(c"identity_recheck");
    let runtime = game::runtime(object)?;
    (runtime == c::runtime(i) && game::lookup(find, runtime) == object).then_some(())
}
