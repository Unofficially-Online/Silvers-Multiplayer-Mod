//! C-owned fixture records, nesting state and the entry addresses the tests and gate compare.
use x4::c::{Opaque, Word, c_int, c_uint, flag, refer};
use x4::data::{missile_launcher, weapon};
use x4::{Address, gate, pin_ok};

use super::entries_install::{self, Entries};
use super::types::{ACTORS, Move, SLOTS, Sample};
use super::{lua_export, move_apply, samples_find};

/// The weapon and missile launcher both dispatch to Weapon::Move.
const ENTRIES: Entries = Entries {
    installed: &INSTALLED,
    restored: &RESTORED,
    sites: [
        weapon::proposed::site::VTABLE_MOVE_SLOT.rva,
        missile_launcher::proposed::site::VTABLE_MOVE_SLOT.rva,
    ],
    original: |_| weapon::function::MOVE.entry(),
    wrapper: |_| wrapper_c(),
};

/// Verify the Move pin and take the entries before changing the seed flag.
fn install(seed: i32) -> bool {
    if gate::boot_mode() == 0 || entries_install::conflict() || !pin_ok(&weapon::proposed::pin::MOVE_HEAD) {
        return false;
    }
    if !ENTRIES.install() {
        return false;
    }
    SEEDED.set(seed);
    true
}

/// A sample pointer passed by value, including the nesting context's null pointer.
#[derive(Clone, Copy)]
pub struct Gun(*mut Sample);

impl Gun {
    /// Access the live fields only for this operation. The caller may supply a sample outside the table.
    pub fn fields(&self) -> &Sample {
        refer(self.0).expect("weapon sample")
    }
}

/// A row of the static fixture table by zero-based coordinates.
pub fn sample(actor: usize, slot: usize) -> Gun {
    Gun(SAMPLES.as_ptr().cast::<Sample>().wrapping_add(actor * SLOTS + slot))
}

/// The enclosing Move context, saved before entering the guarded scope.
pub fn context() -> (Gun, u32, u32) {
    (Gun(CONTEXT.get()), CONTEXT_ACTOR.get(), CONTEXT_SLOT.get())
}

/// Publish a context in pointer, actor, slot order.
pub fn set_context(gun: Gun, actor: u32, slot: u32) {
    CONTEXT.set(gun.0);
    CONTEXT_ACTOR.set(actor);
    CONTEXT_SLOT.set(slot);
}

/// Run actor_all on the original function and its own TLS lookup.
pub fn other_move(original: Move, object: Opaque) {
    other_move_c(Some(original), object);
}

x4::c_api! {
    module "determinism/physics/weapon" prefix x4wmove;
    functions {
        fn weapon_register(object: Opaque, id: u64, actor: c_uint, slot: c_uint) -> c_int =
            flag(samples_find::register(object, id, actor, slot));
        fn weapon_execute(original: Option<extern "C" fn(Opaque)>, s: *mut Sample, actor: c_uint,
            slot: c_uint, rng: *mut u64, object: Opaque) =
            move_apply::execute(original, Gun(s), actor, slot, Word::from_c(rng), object);
        fn weapon_move(object: Opaque) = move_apply::apply(object);
        fn weapon_swap(index: c_uint, expected: Opaque, value: Opaque) -> c_int =
            flag(ENTRIES.swap(index as usize, Address::new(expected.value()), Address::new(value.value())));
        fn weapon_owned() -> c_int = flag(ENTRIES.owned());
        fn weapon_restore() = ENTRIES.restore();
        fn weapon_install(seed: c_int) -> c_int = flag(install(seed));
    }
    lua {
        lua_register_weapon = lua_export::register;
        lua_weapon = lua_export::sample;
    }
    imports {
        fn wrapper_c() -> Address = "(unsigned char *)weapon_move";
        fn actor_ship(actor: c_uint) -> c_int = "actor_is_ship(actor)";
        fn ship_number(actor: f64) -> c_int = "actor_number_is_ship(actor)";
        fn actor_component(actor: c_uint) -> Address = "actor_components[actor - 1]";
        fn actor_id(actor: c_uint) -> u64 = "actor_ids[actor - 1]";
        fn observe(object: Opaque) = "registry_observe_chain(object, REGISTRY_WEAPON)";
        fn all_on() -> c_int = "actor_all_on()";
        fn other_move_c(original: Option<extern "C" fn(Opaque)>, object: Opaque) =
            "actor_all_weapon_execute(original, object, actor_all_tls_rng())";
        fn seed(domain: u64, tick: u64, actor: c_uint, slot: c_uint, calls: u64) -> u64 =
            "actor_seed(domain, tick, actor, slot, calls, 0)";
        fn count_unwind() = "InterlockedIncrement64((volatile LONG64 *)&weapon_failures)";
        fn count_missing() = "++weapon_failures";
        fn count_call() = "++weapon_calls";
        fn count_registration() = "++weapon_registered";
    }
    c_vars {
        SAMPLES: [[Sample; 32]; 30] = "weapon_samples";
        INSTALLED: c_int = "weapon_installed";
        RESTORED: c_int = "weapon_restored";
        SEEDED: c_int = "weapon_seeded";
        CONTEXT: *mut Sample = "weapon_context";
        CONTEXT_ACTOR: c_uint = "weapon_context_actor";
        CONTEXT_SLOT: c_uint = "weapon_context_slot";
    }
    constants {
        ACTOR_CAPACITY = ACTORS;
        WEAPON_SLOTS = SLOTS;
        WEAPON_ENTRY = weapon::proposed::site::VTABLE_MOVE_SLOT.rva;
        WEAPON_MOVE = weapon::function::MOVE.rva;
        X4_RVA_WEAPON_VTABLE = weapon::global::VTABLE.rva;
        X4_RVA_MISSILE_LAUNCHER_VTABLE = missile_launcher::global::VTABLE.rva;
    }
    layouts {
        type weapon_sample = Sample {
            object: object, id: id, tick: tick, calls: calls, rng_before: rng_before,
            rng_after: rng_after, spawns: spawns,
        };
    }
}
